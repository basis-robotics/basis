#include <cstring>
#include <string>

#include <basis/core/networking/socket.h>
#include <gtest/gtest.h>

using namespace basis::core::networking;

TEST(TcpListenSocket, TestAcceptTimeout) {
  auto maybe_listen_socket = TcpListenSocket::Create(0);
  ASSERT_TRUE(maybe_listen_socket.has_value());
  TcpListenSocket socket{std::move(maybe_listen_socket.value())};
  ASSERT_NE(socket.GetFd(), -1);
  ASSERT_NE(socket.GetPort(), 0);

  auto maybe_client = socket.Accept(1);
  ASSERT_FALSE(maybe_client.has_value());
  ASSERT_EQ(maybe_client.error().first, Socket::ErrorSource::TIMEOUT);
}

namespace {

bool RecvExact(TcpSocket &socket, char *buffer, size_t expected_bytes) {
  size_t total = 0;
  while (total < expected_bytes) {
    const int n = socket.RecvInto(buffer + total, expected_bytes - total);
    if (n <= 0) {
      return false;
    }
    total += static_cast<size_t>(n);
  }
  return true;
}

} // namespace

TEST(TcpListenSocket, TestAcceptAndEcho) {
  auto maybe_listen_socket = TcpListenSocket::Create(0);
  ASSERT_TRUE(maybe_listen_socket.has_value());
  TcpListenSocket socket{std::move(maybe_listen_socket.value())};
  ASSERT_NE(socket.GetFd(), -1);
  const uint16_t port = socket.GetPort();
  ASSERT_NE(port, 0);

  auto maybe_client_socket = TcpSocket::Connect("127.0.0.1", port);
  ASSERT_TRUE(maybe_client_socket.has_value());
  TcpSocket client_socket{std::move(maybe_client_socket.value())};

  auto maybe_server_socket = socket.Accept(1);
  ASSERT_TRUE(maybe_server_socket.has_value());
  TcpSocket server_socket{std::move(maybe_server_socket.value())};

  const std::string message = "Hello, World!";
  const int sent = client_socket.Send(reinterpret_cast<const std::byte *>(message.c_str()), message.size() + 1);
  ASSERT_EQ(sent, static_cast<int>(message.size() + 1));

  char buffer[1024] = {};
  ASSERT_TRUE(RecvExact(server_socket, buffer, message.size() + 1));
  ASSERT_STREQ(buffer, message.c_str());

  const std::string response = "Goodbye, World!";
  memset(buffer, 0, sizeof(buffer));
  const int resp_sent = server_socket.Send(reinterpret_cast<const std::byte *>(response.c_str()), response.size() + 1);
  ASSERT_EQ(resp_sent, static_cast<int>(response.size() + 1));

  ASSERT_TRUE(RecvExact(client_socket, buffer, response.size() + 1));
  ASSERT_STREQ(buffer, response.c_str());
}

TEST(TcpListenSocket, TestPeerDisconnectReturnsZero) {
  auto maybe_listen_socket = TcpListenSocket::Create(0);
  ASSERT_TRUE(maybe_listen_socket.has_value());
  TcpListenSocket listen_socket{std::move(maybe_listen_socket.value())};
  const uint16_t port = listen_socket.GetPort();
  ASSERT_NE(port, 0);

  std::optional<TcpSocket> server_socket;
  {
    auto maybe_client = TcpSocket::Connect("127.0.0.1", port);
    ASSERT_TRUE(maybe_client.has_value());
    auto maybe_server = listen_socket.Accept(1);
    ASSERT_TRUE(maybe_server.has_value());
    server_socket.emplace(std::move(maybe_server.value()));
  }

  // Client socket is closed; server RecvInto should observe EOF (0 bytes).
  char buffer[16] = {};
  ASSERT_EQ(server_socket->RecvInto(buffer, sizeof(buffer)), 0);
}
