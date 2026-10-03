#include "sentineldns/ipc_server.hpp"
#include "sentineldns/cache.hpp"
#include "sentineldns/policy_engine.hpp"
#include <cassert>
#include <cstdio>
#include <cstring>
#include <iostream>
#include <string>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
typedef SOCKET ipc_socket_t;
#define CLOSE_IPC(s) closesocket(s)
#else
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
typedef int ipc_socket_t;
#define CLOSE_IPC(s) close(s)
#endif

namespace {
using namespace sentineldns;

#ifdef _WIN32
struct WinSockInit {
  WinSockInit() {
    WSADATA wsaData;
    WSAStartup(MAKEWORD(2, 2), &wsaData);
  }
  ~WinSockInit() {
    WSACleanup();
  }
};
void ensure_winsock() {
  static WinSockInit init;
  (void)init;
}
#else
void ensure_winsock() {}
#endif

std::string send_ipc_req(ipc_socket_t sock, const std::string& request) {
  std::string line = request + "\n";
  send(sock, line.data(), static_cast<int>(line.size()), 0);
  std::string response;
  char ch;
  while (recv(sock, &ch, 1, 0) > 0) {
    if (ch == '\n') break;
    response.push_back(ch);
  }
  return response;
}

void ipc_server_end_to_end_test() {
  ensure_winsock();
  PolicyEngine policy;
  MemoryCache cache;
  Resolver resolver;
  MemoryTelemetry telemetry;

  std::string sock_path = "test_ipc.sock";
  bool shutdown_called = false;
  IpcServer server(policy, cache, resolver, telemetry, sock_path, [&]() { shutdown_called = true; });

  assert(server.start());
  assert(server.is_running());

#ifndef _WIN32
  // The socket's file mode is the access control; bind() alone would leave it
  // at the umask default and let any local user push a policy.set.
  struct stat sock_stat{};
  assert(stat(sock_path.c_str(), &sock_stat) == 0);
  assert((sock_stat.st_mode & 07777) == 0600);
#endif

  ipc_socket_t client = socket(AF_UNIX, SOCK_STREAM, 0);
  assert(client != ~static_cast<ipc_socket_t>(0));

  sockaddr_un addr{};
  std::memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  std::strncpy(addr.sun_path, sock_path.c_str(), sizeof(addr.sun_path) - 1);

  assert(connect(client, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);

  // 1. Hello handshake
  std::string res = send_ipc_req(client, "{\"v\":1,\"id\":1,\"type\":\"hello\",\"payload\":{\"protocol_version\":1}}");
  assert(res.find("\"ok\":true") != std::string::npos);

  // 2. Set policy (study mode, default: block, allow khanacademy.org)
  res = send_ipc_req(client, "{\"v\":1,\"id\":2,\"type\":\"policy.set\",\"default\":\"block\",\"rules\":[{\"action\":\"allow\",\"pattern\":\"khanacademy.org\",\"reason\":\"math study\"}]}");
  assert(res.find("\"ok\":true") != std::string::npos);

  // 3. Domain check - khanacademy.org (allowed)
  res = send_ipc_req(client, "{\"v\":1,\"id\":3,\"type\":\"domains.check\",\"domain\":\"khanacademy.org\"}");
  assert(res.find("\"decision\":\"allow\"") != std::string::npos);
  assert(res.find("math study") != std::string::npos);

  // 4. Domain check - evil.com (blocked by default)
  res = send_ipc_req(client, "{\"v\":1,\"id\":4,\"type\":\"domains.check\",\"domain\":\"evil.com\"}");
  assert(res.find("\"decision\":\"block\"") != std::string::npos);

  // 5. Read active policy
  res = send_ipc_req(client, "{\"v\":1,\"id\":5,\"type\":\"policy.get\"}");
  assert(res.find("\"default\":\"block\"") != std::string::npos);
  assert(res.find("khanacademy.org") != std::string::npos);

  // 6. Cache flush
  res = send_ipc_req(client, "{\"v\":1,\"id\":6,\"type\":\"cache.flush\"}");
  assert(res.find("\"ok\":true") != std::string::npos);

  // 7. Status get
  res = send_ipc_req(client, "{\"v\":1,\"id\":7,\"type\":\"status.get\"}");
  assert(res.find("\"listening\":true") != std::string::npos);

  // 8. Shutdown
  res = send_ipc_req(client, "{\"v\":1,\"id\":8,\"type\":\"shutdown\"}");
  assert(res.find("\"ok\":true") != std::string::npos);
  assert(shutdown_called);

  CLOSE_IPC(client);
  server.stop();
  assert(!server.is_running());
}

} // namespace

int main() {
  ipc_server_end_to_end_test();
  std::cout << "IPC server test passed.\n";
  return 0;
}
