#include "sentineldns/resolver.hpp"
#include "sentineldns/dns_wire.hpp"
#include <chrono>
#include <cstring>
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
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int res_socket_t;
#define INVALID_RES_SOCK (-1)
#define CLOSE_RES_SOCK(s) close(s)
#endif

namespace sentineldns {

namespace {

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

DnsAnswer parse_dns_response_records(const std::vector<std::uint8_t>& packet) {
  if (packet.size() < 12) return {};
  std::uint16_t qdcount = (static_cast<std::uint16_t>(packet[4]) << 8) | packet[5];
  std::uint16_t ancount = (static_cast<std::uint16_t>(packet[6]) << 8) | packet[7];
  if (ancount == 0) return {};

  std::size_t offset = 12;
  for (std::uint16_t i = 0; i < qdcount; ++i) {
    while (offset < packet.size()) {
      std::uint8_t len = packet[offset];
      if (len == 0) { offset += 1; break; }
      if ((len & 0xC0) == 0xC0) { offset += 2; break; }
      offset += 1 + len;
    }
    offset += 4;
    if (offset > packet.size()) return {};
  }

  std::vector<std::string> records;
  std::chrono::seconds max_ttl{0};

  for (std::uint16_t i = 0; i < ancount && offset < packet.size(); ++i) {
    while (offset < packet.size()) {
      std::uint8_t len = packet[offset];
      if (len == 0) { offset += 1; break; }
      if ((len & 0xC0) == 0xC0) { offset += 2; break; }
      offset += 1 + len;
    }
    if (offset + 10 > packet.size()) break;
    std::uint16_t type = (static_cast<std::uint16_t>(packet[offset]) << 8) | packet[offset + 1];
    std::uint32_t ttl = (static_cast<std::uint32_t>(packet[offset + 4]) << 24) |
                        (static_cast<std::uint32_t>(packet[offset + 5]) << 16) |
                        (static_cast<std::uint32_t>(packet[offset + 6]) << 8) |
                        static_cast<std::uint32_t>(packet[offset + 7]);
    std::uint16_t rdlength = (static_cast<std::uint16_t>(packet[offset + 8]) << 8) | packet[offset + 9];
    offset += 10;
    if (offset + rdlength > packet.size()) break;

    if (type == 1 && rdlength == 4) {
      char ip[INET_ADDRSTRLEN]{};
      sockaddr_in sa{};
      std::memcpy(&sa.sin_addr, &packet[offset], 4);
      inet_ntop(AF_INET, &sa.sin_addr, ip, sizeof(ip));
      records.push_back(ip);
      if (ttl > static_cast<std::uint32_t>(max_ttl.count())) max_ttl = std::chrono::seconds(ttl);
    } else if (type == 28 && rdlength == 16) {
      char ip[INET6_ADDRSTRLEN]{};
      sockaddr_in6 sa6{};
      std::memcpy(&sa6.sin6_addr, &packet[offset], 16);
      inet_ntop(AF_INET6, &sa6.sin6_addr, ip, sizeof(ip));
      records.push_back(ip);
      if (ttl > static_cast<std::uint32_t>(max_ttl.count())) max_ttl = std::chrono::seconds(ttl);
    }
    offset += rdlength;
  }

  return DnsAnswer{records, max_ttl};
}

std::uint16_t string_to_qtype(const std::string& type_str) {
  if (type_str == "AAAA") return 28;
  return 1; // Default to A
}

} // namespace

Resolver::Resolver(std::string upstream_address, unsigned short upstream_port,
                   std::chrono::milliseconds timeout, int max_retries)
    : upstream_address_(std::move(upstream_address)), upstream_port_(upstream_port),
      timeout_(timeout), max_retries_(max_retries) {}

DnsAnswer Resolver::resolve(const QueryContext& query) {
  ensure_winsock();
  res_socket_t sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock == INVALID_RES_SOCK) return {};

  sockaddr_in target{};
  std::memset(&target, 0, sizeof(target));
  target.sin_family = AF_INET;
  target.sin_port = htons(upstream_port_);
  if (inet_pton(AF_INET, upstream_address_.c_str(), &target.sin_addr) <= 0) {
    CLOSE_RES_SOCK(sock);
    return {};
  }

  DnsQuery wire_query{0x1234, string_to_qtype(query.question.record_type), 1, query.question.domain};
  std::vector<std::uint8_t> req_packet = encode_query(wire_query);

  std::vector<std::uint8_t> resp_buf(2048);

  for (int attempt = 0; attempt <= max_retries_; ++attempt) {
    sendto(sock, reinterpret_cast<const char*>(req_packet.data()), static_cast<int>(req_packet.size()), 0,
           reinterpret_cast<const sockaddr*>(&target), sizeof(target));

    fd_set fds;
    FD_ZERO(&fds);
    FD_SET(sock, &fds);

    timeval tv{};
    tv.tv_sec = static_cast<long>(timeout_.count() / 1000);
    tv.tv_usec = static_cast<long>((timeout_.count() % 1000) * 1000);

    int sel = select(static_cast<int>(sock) + 1, &fds, nullptr, nullptr, &tv);
    if (sel > 0 && FD_ISSET(sock, &fds)) {
      sockaddr_in from{};
      socklen_t from_len = sizeof(from);
      int bytes = recvfrom(sock, reinterpret_cast<char*>(resp_buf.data()), static_cast<int>(resp_buf.size()), 0,
                           reinterpret_cast<sockaddr*>(&from), &from_len);
      if (bytes > 12) {
        resp_buf.resize(static_cast<std::size_t>(bytes));
        CLOSE_RES_SOCK(sock);
        return parse_dns_response_records(resp_buf);
      }
    }
  }

  CLOSE_RES_SOCK(sock);
  return {};
}

bool Resolver::probe(const std::string& address, unsigned short port, long long& rtt_ms, std::string& error_msg) {
  ensure_winsock();
  res_socket_t sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock == INVALID_RES_SOCK) {
    error_msg = "failed to create socket";
    return false;
  }

  sockaddr_in target{};
  std::memset(&target, 0, sizeof(target));
  target.sin_family = AF_INET;
  target.sin_port = htons(port);
  if (inet_pton(AF_INET, address.c_str(), &target.sin_addr) <= 0) {
    CLOSE_RES_SOCK(sock);
    error_msg = "invalid target address";
    return false;
  }

  // Root NS query for reachability probe
  DnsQuery probe_q{0x9999, 1, 1, "a.root-servers.net"};
  std::vector<std::uint8_t> req = encode_query(probe_q);

  auto t_start = std::chrono::steady_clock::now();
  sendto(sock, reinterpret_cast<const char*>(req.data()), static_cast<int>(req.size()), 0,
         reinterpret_cast<const sockaddr*>(&target), sizeof(target));

  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(sock, &fds);

  timeval tv{};
  tv.tv_sec = static_cast<long>(timeout_.count() / 1000);
  tv.tv_usec = static_cast<long>((timeout_.count() % 1000) * 1000);

  int sel = select(static_cast<int>(sock) + 1, &fds, nullptr, nullptr, &tv);
  auto t_end = std::chrono::steady_clock::now();

  if (sel > 0 && FD_ISSET(sock, &fds)) {
    char buf[512];
    sockaddr_in from{};
    socklen_t from_len = sizeof(from);
    int bytes = recvfrom(sock, buf, sizeof(buf), 0, reinterpret_cast<sockaddr*>(&from), &from_len);
    CLOSE_RES_SOCK(sock);
    if (bytes >= 12) {
      rtt_ms = std::chrono::duration_cast<std::chrono::milliseconds>(t_end - t_start).count();
      return true;
    }
  }

  CLOSE_RES_SOCK(sock);
  error_msg = "timeout";
  return false;
}

} // namespace sentineldns
