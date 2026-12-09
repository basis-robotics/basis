#include <test.pb.h>

#include <gtest/gtest.h>

#include <basis/recorder.h>

#include <basis/plugins/serialization/protobuf.h>
#ifdef BASIS_ENABLE_ROS
#include <basis/plugins/serialization/rosmsg.h>
#include <std_msgs/String.h>
#endif

#include <mcap/reader.hpp>

#include <filesystem>
#include <regex>
#include <string>
#include <unordered_map>
#include <vector>

struct ExpectedProtoMessage {
  uint32_t foo = 0;
  float bar = 0.0f;
  std::string baz;
  uint64_t timestamp_ns = 0;
};

template <typename RecorderClass> class TestRecorderT : public testing::Test {
public:
  void SetUp() override { InitializeMCAP(); }

  void TearDown() override {
    CheckWrittenMCAP();
    if (!record_dir.empty()) {
      std::error_code ec;
      std::filesystem::remove_all(record_dir, ec);
    }
  }

  void InitializeMCAP(
      const std::vector<std::pair<std::string, std::regex>> &topic_patterns = basis::Recorder::RECORD_ALL_TOPICS) {
    if (!record_dir.empty()) {
      std::error_code ec;
      std::filesystem::remove_all(record_dir, ec);
    }
    char temp_template[] = "/tmp/basis_recorder_test.XXXXXX";
    char *dir_name = mkdtemp(temp_template);
    ASSERT_NE(dir_name, nullptr);

    spdlog::info("{} {}", ::testing::UnitTest::GetInstance()->current_test_info()->name(), dir_name);

    recorder = std::make_unique<RecorderClass>(dir_name, topic_patterns);
    record_dir = dir_name;
    message_counts_by_file_by_topic.clear();
    expected_protos_by_file_by_topic.clear();
  }

  bool Start(std::string_view output_name = "test") {
    current_mcap_name = std::string(output_name);
    return recorder->Start(output_name);
  }

  bool Split(std::string_view output_name) {
    current_mcap_name = std::string(output_name);
    return recorder->Split(output_name);
  }

  void WriteMessage(const std::string &topic, const basis::OwningSpan &span,
                    const basis::core::MonotonicTime &stamp = basis::core::MonotonicTime::Now()) {
    ASSERT_TRUE(recorder->WriteMessage(topic, span, stamp));
    message_counts_by_file_by_topic[current_mcap_name][topic]++;
  }

  bool RegisterProtobuf(std::string topic_name = "/proto_topic") {
    auto basis_schema = basis::plugins::serialization::protobuf::ProtobufSerializer::DumpSchema<TestProtoStruct>();
    auto mti = basis::plugins::serialization::protobuf::ProtobufSerializer::DeduceMessageTypeInfo<TestProtoStruct>();
    return recorder->RegisterTopic(topic_name, mti, basis_schema);
  }

  void WriteProtobuf(std::string topic_name = "/proto_topic", uint32_t foo = 3, float bar = 8.5f,
                     std::string baz = "baz") {
    TestProtoStruct msg;
    msg.set_foo(foo);
    msg.set_bar(bar);
    msg.set_baz(baz);

    auto [bytes, size] = basis::SerializeToBytes(msg);
    std::shared_ptr<const std::byte[]> owning_bytes = std::move(bytes);
    std::span<const std::byte> view(owning_bytes.get(), size);
    const basis::core::MonotonicTime stamp = basis::core::MonotonicTime::Now();
    WriteMessage(topic_name, {owning_bytes, view}, stamp);
    expected_protos_by_file_by_topic[current_mcap_name][topic_name].push_back(
        {.foo = foo, .bar = bar, .baz = std::move(baz), .timestamp_ns = static_cast<uint64_t>(stamp.nsecs)});
  }

  void RegisterAndWriteProtobuf() {
    ASSERT_TRUE(RegisterProtobuf());
    WriteProtobuf();
  }

#ifdef BASIS_ENABLE_ROS
  void RegisterAndWriteRos() {
    spdlog::info("RegisterAndWriteRos");

    std_msgs::String msg;
    msg.data = "foobar";

    auto basis_schema = basis::plugins::serialization::RosmsgSerializer::DumpSchema<std_msgs::String>();
    auto mti = basis::plugins::serialization::RosmsgSerializer::DeduceMessageTypeInfo<std_msgs::String>();

    ASSERT_TRUE(recorder->RegisterTopic("/ros_topic", mti, basis_schema));

    auto [bytes, size] = basis::SerializeToBytes(msg);
    std::shared_ptr<const std::byte[]> owning_bytes = std::move(bytes);
    std::span<const std::byte> view(owning_bytes.get(), size);

    WriteMessage("/ros_topic", {owning_bytes, view});
  }
#endif

  void CheckWrittenMCAP() {
    if (!recorder) {
      return;
    }
    recorder->Stop();

    for (auto &[name, counts] : message_counts_by_file_by_topic) {
      const std::string filename = (record_dir / (name + ".mcap")).string();
      mcap::McapReader reader;
      ASSERT_TRUE(reader.open(filename).ok()) << filename;
      ASSERT_TRUE(reader.readSummary(mcap::ReadSummaryMethod::NoFallbackScan).ok()) << filename;
      const auto stats = reader.statistics();
      ASSERT_NE(stats, std::nullopt);

      ASSERT_EQ(stats->channelMessageCounts.size(), counts.size());

      const auto channels = reader.channels();
      for (const auto &[channel_id, count] : stats->channelMessageCounts) {
        const auto &channel = channels.at(channel_id);
        ASSERT_EQ(counts[channel->topic], count);
        EXPECT_TRUE(channel->metadata.contains(basis::core::serialization::MCAP_CHANNEL_METADATA_SERIALIZER));
        EXPECT_TRUE(channel->metadata.contains(basis::core::serialization::MCAP_CHANNEL_METADATA_HASH_ID));
        EXPECT_TRUE(channel->metadata.contains(basis::core::serialization::MCAP_CHANNEL_METADATA_READABLE_SCHEMA));
      }

      // Read back and verify deserialized protobuf payloads and timestamps.
      std::unordered_map<std::string, size_t> seen_per_topic;
      for (const auto &msg_view : reader.readMessages()) {
        const std::string &topic = msg_view.channel->topic;
        auto file_it = expected_protos_by_file_by_topic.find(name);
        if (file_it == expected_protos_by_file_by_topic.end()) {
          continue;
        }
        auto topic_it = file_it->second.find(topic);
        if (topic_it == file_it->second.end()) {
          continue;
        }

        const size_t idx = seen_per_topic[topic]++;
        ASSERT_LT(idx, topic_it->second.size());
        const ExpectedProtoMessage &expected = topic_it->second[idx];

        auto parsed = basis::DeserializeFromSpan<TestProtoStruct>(
            {reinterpret_cast<const std::byte *>(msg_view.message.data), msg_view.message.dataSize});
        ASSERT_NE(parsed, nullptr);
        EXPECT_EQ(parsed->foo(), expected.foo);
        EXPECT_FLOAT_EQ(parsed->bar(), expected.bar);
        EXPECT_EQ(parsed->baz(), expected.baz);
        EXPECT_EQ(msg_view.message.logTime, expected.timestamp_ns);
      }

      if (auto file_it = expected_protos_by_file_by_topic.find(name);
          file_it != expected_protos_by_file_by_topic.end()) {
        for (const auto &[topic, expected_list] : file_it->second) {
          EXPECT_EQ(seen_per_topic[topic], expected_list.size()) << "Topic: " << topic;
        }
      }
    }
  }

  std::filesystem::path record_dir;
  std::unique_ptr<RecorderClass> recorder;
  std::string current_mcap_name;
  std::unordered_map<std::string, std::unordered_map<std::string, size_t>> message_counts_by_file_by_topic;
  std::unordered_map<std::string, std::unordered_map<std::string, std::vector<ExpectedProtoMessage>>>
      expected_protos_by_file_by_topic;
};

using TestRecorder = TestRecorderT<basis::Recorder>;

TEST_F(TestRecorder, BasicTest) {
  ASSERT_TRUE(Start());

  RegisterAndWriteProtobuf();
}

TEST_F(TestRecorder, OutOfOrder) {
  ASSERT_TRUE(RegisterProtobuf());

  ASSERT_TRUE(Start());

  WriteProtobuf();
}

TEST_F(TestRecorder, Split) {
  for (char c = 'a'; c <= 'z'; c++) {
    ASSERT_TRUE(RegisterProtobuf(fmt::format("/{}", c)));
  }

  ASSERT_TRUE(Start());

  for (char c = 'a'; c <= 'z'; c++) {
    WriteProtobuf(fmt::format("/{}", c), static_cast<uint32_t>(c), 1.5f, std::string(1, c));
  }

  ASSERT_TRUE(Split("test2"));

  for (char c = 'z'; c >= 'a'; c--) {
    WriteProtobuf(fmt::format("/{}", c), static_cast<uint32_t>(c) + 100, 2.5f, "split1");
    WriteProtobuf(fmt::format("/{}", c), static_cast<uint32_t>(c) + 200, 3.5f, "split2");
  }
}

TEST_F(TestRecorder, TopicPatternFilter) {
  InitializeMCAP({{"/allowed/.*", std::regex("/allowed/.*")}});
  ASSERT_TRUE(Start());

  EXPECT_TRUE(RegisterProtobuf("/allowed/topic"));
  // Re-registering an allowed topic returns true.
  EXPECT_TRUE(RegisterProtobuf("/allowed/topic"));

  EXPECT_FALSE(RegisterProtobuf("/blocked/topic"));
  // Re-registering a filtered topic continues to return false.
  EXPECT_FALSE(RegisterProtobuf("/blocked/topic"));

  WriteProtobuf("/allowed/topic", 7, 4.25f, "filtered_ok");
}

#ifdef BASIS_ENABLE_ROS

TEST_F(TestRecorder, Ros) {
  ASSERT_TRUE(Start());

  RegisterAndWriteRos();
}

TEST_F(TestRecorder, Mixed) {
  ASSERT_TRUE(Start());

  RegisterAndWriteProtobuf();
  RegisterAndWriteRos();
}

#endif

using TestAsyncRecorder = TestRecorderT<basis::AsyncRecorder>;

TEST_F(TestAsyncRecorder, BasicTest) {
  ASSERT_TRUE(Start());

  RegisterAndWriteProtobuf();
}

TEST_F(TestAsyncRecorder, OutOfOrder) {
  ASSERT_TRUE(RegisterProtobuf());

  ASSERT_TRUE(Start());

  WriteProtobuf("/proto_topic", 11, 2.5f, "async_out_of_order");
}

TEST_F(TestAsyncRecorder, DrainsQueuedMessagesOnStop) {
  ASSERT_TRUE(Start());
  ASSERT_TRUE(RegisterProtobuf("/async_batch"));

  for (uint32_t i = 0; i < 50; i++) {
    WriteProtobuf("/async_batch", i, static_cast<float>(i) * 0.5f, fmt::format("msg_{}", i));
  }
}