#include "sentineldns/resolver.hpp"
#include <cassert>
#include <cstring>
#include <iostream>
#include <thread>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET res_socket_t;
#define INVALID_RES_SOCK INVALID_SOCKET
#define CLOSE_RES_SOCK(s) closesocket(s)
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int res_socket_t;
#define INVALID_RES_SOCK (-1)
#define CLOSE_RES_SOCK(s) close(s)
#endif

namespace {
using namespace sentineldns;

#ifdef _WIN32
struct WinsockInit {
  WinsockInit() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); }
  ~WinsockInit() { WSACleanup(); }
};
void ensure_winsock() { static WinsockInit init; (void)init; }
#else
void ensure_winsock() {}
#endif

void resolver_default_initialization() {
  Resolver resolver("1.1.1.1", 53);
  assert(resolver.upstream_address() == "1.1.1.1");
  assert(resolver.upstream_port() == 53);
}

void resolver_unreachable_upstream_returns_empty_answer() {
  Resolver resolver("127.0.0.1", 59999, std::chrono::milliseconds(50), 0);
  QueryContext q{DnsQuestion{"example.com", "A"}, "client-1", {}};
  DnsAnswer ans = resolver.resolve(q);
  assert(ans.records.empty());
}

void resolver_probe_unreachable_upstream() {
  Resolver resolver("127.0.0.1", 59999, std::chrono::milliseconds(50), 0);
  long long rtt_ms = 0;
  std::string err;
  bool ok = resolver.probe("127.0.0.1", 59999, rtt_ms, err);
  assert(!ok);
  assert(err == "timeout");
}

// --- response-correlation tests -------------------------------------------
// A real off-path attacker reaches the resolver first. These bind a local UDP
// socket, learn where the resolver is listening from its own query, and build a
// well-formed answer for it. Each test picks which socket sends, so every
// validation gate is isolated: a correct answer from the wrong source has to be
// rejected by source validation alone, not incidentally by a size or ID check.

enum class Spoof { kNone, kWrongId, kWrongQuestion };

// One A record for 203.0.113.7 (RFC 5737), name compressed to offset 12.
const std::uint8_t kAnswerRr[] = {0xC0, 0x0C, 0x00, 0x01, 0x00, 0x01, 0x00,
                                  0x00, 0x00, 0x3C, 0x00, 0x04, 0xCB, 0x00, 0x71, 0x07};

res_socket_t bind_udp(unsigned short& port_out) {
  ensure_winsock();
  res_socket_t s = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  assert(s != INVALID_RES_SOCK);
  sockaddr_in addr{};
  std::memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
  addr.sin_port = 0;
  assert(bind(s, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0);
  socklen_t len = sizeof(addr);
  assert(getsockname(s, reinterpret_cast<sockaddr*>(&addr), &len) == 0);
  port_out = ntohs(addr.sin_port);
  return s;
}

// Blocks until the resolver's query arrives, then builds the answer without
// sending it. Returns the resolver's address so the caller can send from
// whichever socket it wants to test.
sockaddr_in build_reply(res_socket_t sock, Spoof spoof, std::vector<std::uint8_t>& reply) {
  std::vector<std::uint8_t> buf(2048);
  sockaddr_in client{};
  socklen_t client_len = sizeof(client);
  const int bytes = recvfrom(sock, reinterpret_cast<char*>(buf.data()),
                             static_cast<int>(buf.size()), 0,
                             reinterpret_cast<sockaddr*>(&client), &client_len);
  assert(bytes > 12);
  buf.resize(static_cast<std::size_t>(bytes));

  buf[2] = static_cast<std::uint8_t>(buf[2] | 0x80);  // QR: this is a response
  if (spoof == Spoof::kWrongId) buf[0] = static_cast<std::uint8_t>(buf[0] ^ 0xFF);
  if (spoof == Spoof::kWrongQuestion) buf[13] = static_cast<std::uint8_t>(buf[13] ^ 0x20);
  buf[6] = 0; buf[7] = 1;  // ANCOUNT = 1
  buf.insert(buf.end(), kAnswerRr, kAnswerRr + sizeof(kAnswerRr));
  reply = buf;
  return client;
}

void send_reply(res_socket_t from, sockaddr_in to, const std::vector<std::uint8_t>& reply) {
  sendto(from, reinterpret_cast<const char*>(reply.data()), static_cast<int>(reply.size()), 0,
         reinterpret_cast<sockaddr*>(&to), sizeof(to));
}

void resolver_accepts_correlated_response() {
  unsigned short port = 0;
  res_socket_t upstream = bind_udp(port);
  std::vector<std::uint8_t> reply;
  sockaddr_in client{};
  Resolver resolver("127.0.0.1", port, std::chrono::milliseconds(1000), 0);

  std::thread server([&]() {
    client = build_reply(upstream, Spoof::kNone, reply);
    send_reply(upstream, client, reply);
  });
  QueryContext q{DnsQuestion{"example.com", "A"}, "client-1", {}};
  const DnsAnswer ans = resolver.resolve(q);
  server.join();
  CLOSE_RES_SOCK(upstream);

  assert(ans.records.size() == 1);
  assert(ans.records[0] == "203.0.113.7");
}

void resolver_rejects_wrong_transaction_id() {
  unsigned short port = 0;
  res_socket_t upstream = bind_udp(port);
  std::vector<std::uint8_t> reply;
  sockaddr_in client{};
  Resolver resolver("127.0.0.1", port, std::chrono::milliseconds(150), 0);

  std::thread server([&]() {
    client = build_reply(upstream, Spoof::kWrongId, reply);
    send_reply(upstream, client, reply);
  });
  QueryContext q{DnsQuestion{"example.com", "A"}, "client-1", {}};
  const DnsAnswer ans = resolver.resolve(q);
  server.join();
  CLOSE_RES_SOCK(upstream);

  assert(ans.records.empty());
}

void resolver_rejects_wrong_question() {
  unsigned short port = 0;
  res_socket_t upstream = bind_udp(port);
  std::vector<std::uint8_t> reply;
  sockaddr_in client{};
  Resolver resolver("127.0.0.1", port, std::chrono::milliseconds(150), 0);

  std::thread server([&]() {
    client = build_reply(upstream, Spoof::kWrongQuestion, reply);
    send_reply(upstream, client, reply);
  });
  QueryContext q{DnsQuestion{"example.com", "A"}, "client-1", {}};
  const DnsAnswer ans = resolver.resolve(q);
  server.join();
  CLOSE_RES_SOCK(upstream);

  assert(ans.records.empty());
}

// A perfectly correlated answer — right ID, right question, right record — sent
// from a different source port than the configured upstream.
void resolver_rejects_wrong_source_address() {
  unsigned short port = 0;
  res_socket_t upstream = bind_udp(port);
  unsigned short spoof_port = 0;
  res_socket_t spoofer = bind_udp(spoof_port);
  assert(spoof_port != port);

  std::vector<std::uint8_t> reply;
  sockaddr_in client{};
  Resolver resolver("127.0.0.1", port, std::chrono::milliseconds(150), 0);

  std::thread server([&]() {
    client = build_reply(upstream, Spoof::kNone, reply);
    send_reply(spoofer, client, reply);
  });
  QueryContext q{DnsQuestion{"example.com", "A"}, "client-1", {}};
  const DnsAnswer ans = resolver.resolve(q);
  server.join();
  CLOSE_RES_SOCK(upstream);
  CLOSE_RES_SOCK(spoofer);

  assert(ans.records.empty());
}

// The same spoof must not be reportable as "the upstream answered".
void resolver_probe_rejects_spoofed_source() {
  unsigned short port = 0;
  res_socket_t upstream = bind_udp(port);
  unsigned short spoof_port = 0;
  res_socket_t spoofer = bind_udp(spoof_port);

  std::vector<std::uint8_t> reply;
  sockaddr_in client{};
  Resolver resolver("127.0.0.1", port, std::chrono::milliseconds(150), 0);

  std::thread server([&]() {
    client = build_reply(upstream, Spoof::kNone, reply);
    send_reply(spoofer, client, reply);
  });
  long long rtt_ms = 0;
  std::string err;
  const bool ok = resolver.probe("127.0.0.1", port, rtt_ms, err);
  server.join();
  CLOSE_RES_SOCK(upstream);
  CLOSE_RES_SOCK(spoofer);

  assert(!ok);
}

} // namespace

int main() {
  resolver_default_initialization();
  resolver_unreachable_upstream_returns_empty_answer();
  resolver_probe_unreachable_upstream();
  resolver_accepts_correlated_response();
  resolver_rejects_wrong_transaction_id();
  resolver_rejects_wrong_question();
  resolver_rejects_wrong_source_address();
  resolver_probe_rejects_spoofed_source();
  std::cout << "Resolver unit tests passed.\n";
  return 0;
}