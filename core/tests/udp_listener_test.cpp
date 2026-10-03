#include "sentineldns/udp_listener.hpp"
#include "sentineldns/cache.hpp"
#include "sentineldns/dns_wire.hpp"
#include "sentineldns/policy_engine.hpp"
#include <cassert>
#include <cstring>
#include <iostream>

#ifdef _WIN32
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define CLOSE_SOCK(s) closesocket(s)
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int socket_t;
#define CLOSE_SOCK(s) close(s)
#endif

namespace {
using namespace sentineldns;

class StubResolver final : public IResolver {
 public:
  DnsAnswer resolve(const QueryContext& q) override {
    if (q.question.domain == "example.com") {
      return DnsAnswer{{"93.184.216.34"}, std::chrono::seconds(300)};
    }
    return DnsAnswer{};
  }
};

#include "sentineldns/telemetry.hpp"
#include "sentineldns/threat_engine.hpp"

namespace {
using namespace sentineldns;

void udp_listener_end_to_end_test() {
  PolicyEngine policy({Policy{"r1", "block.example.com", Decision::block, true, "blocked"}});
  MemoryCache cache;
  StubResolver resolver;
  ThreatEngine threat;
  NullTelemetry telemetry;

  DnsServer server(policy, cache, resolver, threat, telemetry);
  unsigned short port = 53545;
  UdpListener listener(server, "127.0.0.1", port);

  assert(listener.start());
  assert(listener.is_running());

  // Create client socket
  socket_t client = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  assert(client != ~static_cast<socket_t>(0));

  sockaddr_in server_addr{};
  std::memset(&server_addr, 0, sizeof(server_addr));
  server_addr.sin_family = AF_INET;
  server_addr.sin_port = htons(port);
  inet_pton(AF_INET, "127.0.0.1", &server_addr.sin_addr);

  // Send query for example.com
  DnsQuery query1{0x1234, 1, 1, "example.com"};
  auto packet1 = encode_query(query1);
  sendto(client, reinterpret_cast<const char*>(packet1.data()), static_cast<int>(packet1.size()), 0,
         reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr));

  std::vector<std::uint8_t> resp_buf(2048);
  sockaddr_in from_addr{};
  socklen_t from_len = sizeof(from_addr);

  int r = recvfrom(client, reinterpret_cast<char*>(resp_buf.data()), static_cast<int>(resp_buf.size()), 0,
                   reinterpret_cast<sockaddr*>(&from_addr), &from_len);
  assert(r > 12);
  resp_buf.resize(static_cast<std::size_t>(r));

  // Verify response header RCODE is 0 (NOERROR)
  std::uint16_t flags = (static_cast<std::uint16_t>(resp_buf[2]) << 8) | resp_buf[3];
  std::uint16_t rcode = flags & 0x000F;
  assert(rcode == 0);

  // Send blocked query
  DnsQuery query2{0x5678, 1, 1, "block.example.com"};
  auto packet2 = encode_query(query2);
  sendto(client, reinterpret_cast<const char*>(packet2.data()), static_cast<int>(packet2.size()), 0,
         reinterpret_cast<sockaddr*>(&server_addr), sizeof(server_addr));

  r = recvfrom(client, reinterpret_cast<char*>(resp_buf.data()), static_cast<int>(resp_buf.size()), 0,
               reinterpret_cast<sockaddr*>(&from_addr), &from_len);
  assert(r >= 12);
  resp_buf.resize(static_cast<std::size_t>(r));

  flags = (static_cast<std::uint16_t>(resp_buf[2]) << 8) | resp_buf[3];
  rcode = flags & 0x000F;
  assert(rcode == 5); // REFUSED

  CLOSE_SOCK(client);
  listener.stop();
  assert(!listener.is_running());
}

} // namespace

int main() {
  udp_listener_end_to_end_test();
  std::cout << "UDP listener test passed.\n";
  return 0;
}
