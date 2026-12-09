#include <basis/core/coordinator.h>
#include <basis/core/coordinator_connector.h>
#include <basis/core/transport/transport_manager.h>
#include <spdlog/cfg/env.h>

#include <gtest/gtest.h>

#include <chrono>
#include <thread>

namespace {

template <typename Predicate>
bool WaitUntil(Predicate &&predicate, std::chrono::milliseconds timeout = std::chrono::milliseconds(2000)) {
  const auto deadline = std::chrono::steady_clock::now() + timeout;
  while (std::chrono::steady_clock::now() < deadline) {
    if (predicate()) {
      return true;
    }
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
  return predicate();
}

} // namespace

struct TestTransportManager : public basis::core::transport::TransportManager {
  TestTransportManager() : TransportManager(nullptr) {
    // Ensure we actually test the coordinator and not just transport manager
    // todo: we can just make two transport managers
    use_local_publishers_for_subscribers = false;
  }

  /**
   * Clear local publisher info, ensuring we only pull data from the coordinator
   */
  void ClearLocalPublisherInfo() {}
};

TEST(TestCoordinator, BasicTest) {
  spdlog::cfg::load_env_levels();

  basis::core::transport::Coordinator coordinator = *basis::core::transport::Coordinator::Create();

  auto connector = basis::core::transport::CoordinatorConnector::Create();
  ASSERT_NE(connector, nullptr);

  basis::core::transport::PublisherInfo pub_info;
  pub_info.publisher_id = basis::core::transport::CreatePublisherId();
  pub_info.topic = "test_topic";
  pub_info.transport_info["net_tcp"] = "1234";

  basis::core::transport::proto::TransportManagerInfo sent_info;
  *sent_info.add_publishers() = pub_info.ToProto();

  connector->SendTransportManagerInfo(sent_info);

  using Serializer = basis::SerializationHandler<basis::core::transport::proto::TransportManagerInfo>::type;
  // Dump a few schemas
  std::vector<basis::core::serialization::MessageSchema> schemas = {
      Serializer::DumpSchema<basis::core::transport::proto::TransportManagerInfo>(),
      Serializer::DumpSchema<basis::core::transport::proto::MessageSchema>()};

  connector->SendSchemas(schemas);
  ASSERT_TRUE(WaitUntil([&]() {
    coordinator.Update();
    return coordinator.GetKnownSchemas().size() == 2;
  }));

  std::string proto = Serializer::SERIALIZER_ID;
  std::array<std::string, 3> invalids = {proto + ":foo", proto + ":bar", proto + ":baz"};

  connector->RequestSchemas(invalids);
  ASSERT_TRUE(WaitUntil([&]() {
    coordinator.Update();
    connector->Update();
    return connector->errors_from_coordinator.size() == 1;
  }));

  connector->errors_from_coordinator.clear();

  std::string request = proto + ":" + schemas[0].name;
  connector->RequestSchemas({&request, 1});
  ASSERT_TRUE(WaitUntil([&]() {
    coordinator.Update();
    connector->Update();
    return connector->TryGetSchema(request) != nullptr;
  }));

  ASSERT_TRUE(connector->errors_from_coordinator.empty())
      << "Unexpected coordinator error: " << connector->errors_from_coordinator.front();
}

// todo: explicitly check that connector and coordinator can consume multiple messages at once

struct TestRawStruct {
  uint32_t foo = 3;
  float bar = 8.5;
  char baz[4] = "baz";
};

TEST(TestCoordinator, TestPubSubOrder) {
  using namespace basis::core::threading;
  using namespace basis::core::networking;
  using namespace basis::core::transport;
  using namespace basis::plugins::transport;

  basis::core::threading::ThreadPool work_thread_pool(4);
  basis::core::transport::Coordinator coordinator = *basis::core::transport::Coordinator::Create();

  auto connector = basis::core::transport::CoordinatorConnector::Create();
  TestTransportManager transport_manager;
  transport_manager.RegisterTransport("net_tcp", std::make_unique<TcpTransport>());

  auto count_network_publishers = [](const proto::NetworkInfo &network_info) {
    int total = 0;
    for (const auto &[topic, pubs] : network_info.publishers_by_topic()) {
      total += pubs.publishers_size();
    }
    return total;
  };

  auto sync_with_coordinator = [&](int expected_publishers) {
    transport_manager.Update();
    auto info = transport_manager.GetTransportManagerInfo();
    ASSERT_EQ(expected_publishers, info.publishers_size());
    connector->SendTransportManagerInfo(std::move(info));

    ASSERT_TRUE(WaitUntil([&]() {
      coordinator.Update();
      connector->Update();
      if (connector->GetLastNetworkInfo()) {
        transport_manager.HandleNetworkInfo(*connector->GetLastNetworkInfo());
        transport_manager.Update();
        return count_network_publishers(*connector->GetLastNetworkInfo()) == expected_publishers;
      }
      return false;
    }));
  };

  std::atomic<int> callback_times{0};
  TypeErasedSubscriberCallback callback =
      std::function([&]([[maybe_unused]] std::shared_ptr<MessagePacket> raw_msg) { callback_times++; });

  sync_with_coordinator(0);
  {
    auto prev_sub = transport_manager.SubscribeRaw("test_struct", callback, &work_thread_pool, nullptr, {});

    sync_with_coordinator(0);
    auto test_publisher =
        transport_manager.Advertise<TestRawStruct, basis::core::serialization::RawSerializer>("test_struct");

    sync_with_coordinator(1);
    ASSERT_TRUE(WaitUntil([&]() {
      transport_manager.Update();
      return test_publisher->GetTransportSubscriberCount() == 1;
    }));

    {
      auto after_sub = transport_manager.SubscribeRaw("test_struct", callback, &work_thread_pool, nullptr, {});
      sync_with_coordinator(1);
      ASSERT_TRUE(WaitUntil([&]() {
        transport_manager.Update();
        return test_publisher->GetTransportSubscriberCount() == 2;
      }));

      auto send_msg = std::make_shared<const TestRawStruct>();
      test_publisher->Publish(send_msg);
      ASSERT_TRUE(WaitUntil([&]() { return callback_times.load() == 2; }));
    }
    sync_with_coordinator(1);
  }

  // Update and check that we forgot about the publisher
  sync_with_coordinator(0);
}