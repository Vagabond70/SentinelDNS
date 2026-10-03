#include "sentineldns/udp_listener.hpp"
#include "sentineldns/dns_wire.hpp"
#include <algorithm>
#include <cctype>
#include <cstring>
#include <string_view>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
typedef SOCKET socket_t;
#define INVALID_SOCK INVALID_SOCKET
#define CLOSE_SOCK(s) closesocket(s)
#else
#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>
typedef int socket_t;
#define INVALID_SOCK (-1)
#define CLOSE_SOCK(s) close(s)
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

std::string normalize_domain(std::string_view domain) {
  std::size_t end = domain.size();
  while (end > 0 && domain[end - 1] == '.') --end;
  std::string result;
  result.reserve(end);
  for (std::size_t i = 0; i < end; ++i) {
    result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(domain[i]))));
  }
  return result;
}

std::string qtype_to_string(std::uint16_t qtype) {
  if (qtype == 1) return "A";
  if (qtype == 28) return "AAAA";
  if (qtype == 5) return "CNAME";
  if (qtype == 15) return "MX";
  if (qtype == 16) return "TXT";
  return "TYPE" + std::to_string(qtype);
}

} // namespace

UdpListener::UdpListener(DnsServer& server, std::string listen_address, unsigned short listen_port)
    : server_(server), listen_address_(std::move(listen_address)), listen_port_(listen_port) {}

UdpListener::~UdpListener() {
  stop();
}

bool UdpListener::start() {
  if (running_) return true;
  ensure_winsock();

  socket_t sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_UDP);
  if (sock == INVALID_SOCK) return false;

  int opt = 1;
  setsockopt(sock, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));

  sockaddr_in addr{};
  std::memset(&addr, 0, sizeof(addr));
  addr.sin_family = AF_INET;
  addr.sin_port = htons(listen_port_);
  if (inet_pton(AF_INET, listen_address_.c_str(), &addr.sin_addr) <= 0) {
    CLOSE_SOCK(sock);
    return false;
  }

  if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    CLOSE_SOCK(sock);
    return false;
  }

  socket_handle_ = static_cast<std::uintptr_t>(sock);
  running_ = true;
  worker_ = std::thread([this]() { run_loop(); });
  return true;
}

void UdpListener::stop() {
  if (!running_) return;
  running_ = false;

  if (socket_handle_ != ~static_cast<std::uintptr_t>(0)) {
    socket_t sock = static_cast<socket_t>(socket_handle_);
    CLOSE_SOCK(sock);
    socket_handle_ = ~static_cast<std::uintptr_t>(0);
  }

  if (worker_.joinable()) {
    worker_.join();
  }
}

bool UdpListener::step(int timeout_ms) {
  if (socket_handle_ == ~static_cast<std::uintptr_t>(0)) return false;
  socket_t sock = static_cast<socket_t>(socket_handle_);

  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(sock, &fds);

  timeval tv{};
  tv.tv_sec = timeout_ms / 1000;
  tv.tv_usec = (timeout_ms % 1000) * 1000;

  int sel = select(static_cast<int>(sock) + 1, &fds, nullptr, nullptr, &tv);
  if (sel <= 0 || !FD_ISSET(sock, &fds)) return false;

  process_one_packet();
  return true;
}

void UdpListener::process_one_packet() {
  if (socket_handle_ == ~static_cast<std::uintptr_t>(0)) return;
  socket_t sock = static_cast<socket_t>(socket_handle_);

  std::vector<std::uint8_t> buffer(2048);
  sockaddr_in client_addr{};
  socklen_t client_len = sizeof(client_addr);

  int bytes = recvfrom(sock, reinterpret_cast<char*>(buffer.data()), static_cast<int>(buffer.size()), 0,
                       reinterpret_cast<sockaddr*>(&client_addr), &client_len);
  if (bytes <= 0) return;
  buffer.resize(static_cast<std::size_t>(bytes));

  DnsParseResult parsed = parse_query(buffer);
  if (!parsed.ok) return;

  char ip_str[INET_ADDRSTRLEN]{};
  inet_ntop(AF_INET, &client_addr.sin_addr, ip_str, sizeof(ip_str));

  QueryContext ctx{
    DnsQuestion{normalize_domain(parsed.query.qname), qtype_to_string(parsed.query.qtype)},
    std::string(ip_str),
    std::chrono::system_clock::now()
  };

  DnsResponse resp = server_.handle(ctx);
  std::vector<std::uint8_t> resp_packet = encode_response(parsed.query, resp);

  sendto(sock, reinterpret_cast<const char*>(resp_packet.data()), static_cast<int>(resp_packet.size()), 0,
         reinterpret_cast<const sockaddr*>(&client_addr), client_len);
}

void UdpListener::run_loop() {
  while (running_) {
    if (!step(50)) {
      std::this_thread::yield();
    }
  }
}

} // namespace sentineldns
