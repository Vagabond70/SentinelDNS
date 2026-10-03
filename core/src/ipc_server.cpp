#include "sentineldns/ipc_server.hpp"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <sstream>
#include <vector>

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#include <afunix.h>
typedef SOCKET ipc_socket_t;
#define INVALID_IPC_SOCK INVALID_SOCKET
#define CLOSE_IPC_SOCK(s) closesocket(s)
#else
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <unistd.h>
typedef int ipc_socket_t;
#define INVALID_IPC_SOCK (-1)
#define CLOSE_IPC_SOCK(s) close(s)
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

std::string trim(std::string_view s) {
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.front()))) s.remove_prefix(1);
  while (!s.empty() && std::isspace(static_cast<unsigned char>(s.back()))) s.remove_suffix(1);
  return std::string(s);
}

// Simple JSON extraction helpers for NDJSON IPC contract
std::string json_get_string(const std::string& json, const std::string& key) {
  auto pos = json.find("\"" + key + "\"");
  if (pos == std::string::npos) return "";
  pos = json.find(':', pos);
  if (pos == std::string::npos) return "";
  pos = json.find('"', pos);
  if (pos == std::string::npos) return "";
  auto end = json.find('"', pos + 1);
  if (end == std::string::npos) return "";
  return json.substr(pos + 1, end - pos - 1);
}

long long json_get_int(const std::string& json, const std::string& key, long long default_val = -1) {
  auto pos = json.find("\"" + key + "\"");
  if (pos == std::string::npos) return default_val;
  pos = json.find(':', pos);
  if (pos == std::string::npos) return default_val;
  std::size_t start = pos + 1;
  while (start < json.size() && (std::isspace(static_cast<unsigned char>(json[start])) || json[start] == ':')) ++start;
  if (start >= json.size()) return default_val;
  try {
    return std::stoll(json.substr(start));
  } catch (...) {
    return default_val;
  }
}



std::string decision_to_string(Decision d) {
  switch (d) {
    case Decision::allow: return "allow";
    case Decision::block: return "block";
    case Decision::observe: return "observe";
  }
  return "allow";
}

bool parse_decision(const std::string& str, Decision& d) {
  if (str == "allow") { d = Decision::allow; return true; }
  if (str == "block") { d = Decision::block; return true; }
  if (str == "observe") { d = Decision::observe; return true; }
  return false;
}

} // namespace

IpcServer::IpcServer(PolicyEngine& policy_engine, ICache& cache, Resolver& resolver, ITelemetry& telemetry,
                     std::string socket_path, std::function<void()> shutdown_callback)
    : policy_engine_(policy_engine), cache_(cache), resolver_(resolver), telemetry_(telemetry),
      socket_path_(std::move(socket_path)), shutdown_callback_(std::move(shutdown_callback)) {
  start_time_ = std::chrono::steady_clock::now();
}

IpcServer::~IpcServer() {
  stop();
}

bool IpcServer::start() {
  if (running_) return true;
  ensure_winsock();

  if (socket_path_.empty()) return false;

  std::remove(socket_path_.c_str());

  ipc_socket_t sock = socket(AF_UNIX, SOCK_STREAM, 0);
  if (sock == INVALID_IPC_SOCK) return false;

  sockaddr_un addr{};
  std::memset(&addr, 0, sizeof(addr));
  addr.sun_family = AF_UNIX;
  if (socket_path_.size() >= sizeof(addr.sun_path)) {
    CLOSE_IPC_SOCK(sock);
    return false;
  }
  std::strncpy(addr.sun_path, socket_path_.c_str(), sizeof(addr.sun_path) - 1);

  if (bind(sock, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) < 0) {
    CLOSE_IPC_SOCK(sock);
    return false;
  }

#ifndef _WIN32
  // docs/api/ipc.md makes the socket's file mode the access control for the
  // single-user design. bind() only subtracts the umask, so tighten it here and
  // fail closed rather than serve a socket other local users can reach.
  if (chmod(socket_path_.c_str(), 0600) != 0) {
    CLOSE_IPC_SOCK(sock);
    std::remove(socket_path_.c_str());
    return false;
  }
#endif

  if (listen(sock, 5) < 0) {
    CLOSE_IPC_SOCK(sock);
    return false;
  }

  listen_handle_ = static_cast<std::uintptr_t>(sock);
  running_ = true;
  worker_ = std::thread([this]() { run_loop(); });
  return true;
}

void IpcServer::stop() {
  if (!running_) return;
  running_ = false;

  if (listen_handle_ != ~static_cast<std::uintptr_t>(0)) {
    ipc_socket_t sock = static_cast<ipc_socket_t>(listen_handle_);
    CLOSE_IPC_SOCK(sock);
    listen_handle_ = ~static_cast<std::uintptr_t>(0);
  }

  if (!socket_path_.empty()) {
    std::remove(socket_path_.c_str());
  }

  if (worker_.joinable()) {
    worker_.join();
  }
}

bool IpcServer::step(int timeout_ms) {
  if (listen_handle_ == ~static_cast<std::uintptr_t>(0)) return false;
  ipc_socket_t sock = static_cast<ipc_socket_t>(listen_handle_);

  fd_set fds;
  FD_ZERO(&fds);
  FD_SET(sock, &fds);

  timeval tv{};
  tv.tv_sec = timeout_ms / 1000;
  tv.tv_usec = (timeout_ms % 1000) * 1000;

  int sel = select(static_cast<int>(sock) + 1, &fds, nullptr, nullptr, &tv);
  if (sel <= 0 || !FD_ISSET(sock, &fds)) return false;

  sockaddr_un client_addr{};
  socklen_t addr_len = sizeof(client_addr);
  ipc_socket_t client = accept(sock, reinterpret_cast<sockaddr*>(&client_addr), &addr_len);
  if (client != INVALID_IPC_SOCK) {
    handle_connection(static_cast<std::uintptr_t>(client));
  }
  return true;
}

void IpcServer::handle_connection(std::uintptr_t client_handle) {
  ipc_socket_t client = static_cast<ipc_socket_t>(client_handle);
  bool handshaked = false;
  std::string buffer;
  char chunk[1024];

  while (running_) {
    int bytes = recv(client, chunk, sizeof(chunk), 0);
    if (bytes <= 0) break;

    buffer.append(chunk, static_cast<std::size_t>(bytes));
    if (buffer.size() > 1024 * 1024) { // 1 MiB cap per protocol
      break;
    }

    std::size_t pos;
    while ((pos = buffer.find('\n')) != std::string::npos) {
      std::string line = buffer.substr(0, pos);
      buffer.erase(0, pos + 1);

      std::string response = handle_request(line, handshaked);
      if (!response.empty()) {
        response.push_back('\n');
        send(client, response.data(), static_cast<int>(response.size()), 0);
      }
      if (shutdown_requested_) break;
    }
    if (shutdown_requested_) break;
  }
  CLOSE_IPC_SOCK(client);
}

std::string IpcServer::handle_request(const std::string& line, bool& handshaked) {
  std::string trimmed = trim(line);
  if (trimmed.empty()) return "";

  long long id = json_get_int(trimmed, "id", -1);
  std::string type = json_get_string(trimmed, "type");
  long long v = json_get_int(trimmed, "v", -1);

  if (v != 1 || type.empty()) {
    std::ostringstream err;
    err << "{\"v\":1";
    if (id >= 0) err << ",\"id\":" << id;
    err << ",\"ok\":false,\"payload\":{\"code\":\"invalid_message\",\"message\":\"invalid json envelope\"}}";
    return err.str();
  }

  if (!handshaked) {
    if (type != "hello") {
      std::ostringstream err;
      err << "{\"v\":1";
      if (id >= 0) err << ",\"id\":" << id;
      err << ",\"ok\":false,\"payload\":{\"code\":\"bad_version\",\"message\":\"must send hello first\"}}";
      return err.str();
    }
    long long proto_ver = json_get_int(trimmed, "protocol_version", -1);
    if (proto_ver != 1) {
      std::ostringstream err;
      err << "{\"v\":1";
      if (id >= 0) err << ",\"id\":" << id;
      err << ",\"ok\":false,\"payload\":{\"code\":\"bad_version\",\"message\":\"unsupported protocol version\"}}";
      return err.str();
    }
    handshaked = true;
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true}";
    return res.str();
  }

  if (type == "status.get") {
    auto uptime = std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - start_time_).count();
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true,\"payload\":{\"listening\":true,\"uptime_seconds\":" << uptime << "}}";
    return res.str();
  }

  if (type == "stats.get") {
    TelemetryStats st;
    if (auto* mem_tel = dynamic_cast<MemoryTelemetry*>(&telemetry_)) {
      st = mem_tel->stats();
    }
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true,\"payload\":{\"queries_total\":" << st.queries_total
        << ",\"blocked_total\":" << st.blocked_total
        << ",\"cache_hits\":" << st.cache_hits
        << ",\"cache_misses\":" << st.cache_misses
        << ",\"resolver_errors\":" << st.resolver_errors << "}}";
    return res.str();
  }

  if (type == "events.get") {
    std::vector<QueryEvent> evs;
    if (auto* mem_tel = dynamic_cast<MemoryTelemetry*>(&telemetry_)) {
      evs = mem_tel->events();
    }
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true,\"payload\":[";
    bool first = true;
    for (const auto& ev : evs) {
      if (!first) res << ",";
      first = false;
      res << "{\"kind\":\"" << (ev.response.decision == Decision::block ? "blocked" : "allowed")
          << "\",\"domain\":\"" << ev.query.question.domain
          << "\",\"decision\":\"" << decision_to_string(ev.response.decision) << "\"}";
    }
    res << "]}";
    return res.str();
  }

  if (type == "upstream.test") {
    std::string addr = json_get_string(trimmed, "address");
    long long port_arg = json_get_int(trimmed, "port", 53);
    if (addr.empty()) addr = resolver_.upstream_address();
    unsigned short port = (port_arg > 0 && port_arg <= 65535) ? static_cast<unsigned short>(port_arg) : 53;

    long long rtt_ms = 0;
    std::string err_msg;
    bool ok = resolver_.probe(addr, port, rtt_ms, err_msg);

    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    if (ok) {
      res << ",\"ok\":true,\"payload\":{\"address\":\"" << addr << "\",\"port\":" << port << ",\"reachable\":true,\"rtt_ms\":" << rtt_ms << "}}";
    } else {
      res << ",\"ok\":true,\"payload\":{\"address\":\"" << addr << "\",\"port\":" << port << ",\"reachable\":false,\"rtt_ms\":null,\"error\":\"" << err_msg << "\"}}";
    }
    return res.str();
  }

  if (type == "cache.flush") {
    cache_.flush();
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true}";
    return res.str();
  }

  if (type == "domains.check") {
    std::string domain = json_get_string(trimmed, "domain");
    auto eval = policy_engine_.evaluate(QueryContext{DnsQuestion{domain}, "ipc-check", {}});
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true,\"payload\":{\"domain\":\"" << domain << "\",\"decision\":\"" << decision_to_string(eval.decision) << "\",\"reason\":\"" << eval.reason << "\"}}";
    return res.str();
  }

  if (type == "policy.get") {
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true,\"payload\":{\"default\":\"" << decision_to_string(policy_engine_.default_decision()) << "\",\"rules\":[";
    bool first = true;
    for (const auto& r : policy_engine_.policies()) {
      if (!first) res << ",";
      first = false;
      res << "{\"action\":\"" << decision_to_string(r.decision) << "\",\"pattern\":\"" << r.pattern << "\",\"reason\":\"" << r.reason << "\"}";
    }
    res << "]}}";
    return res.str();
  }

  if (type == "policy.set") {
    std::string def_str = json_get_string(trimmed, "default");
    Decision def_decision = Decision::allow;
    if (!parse_decision(def_str, def_decision) || (def_str != "allow" && def_str != "block")) {
      std::ostringstream res;
      res << "{\"v\":1";
      if (id >= 0) res << ",\"id\":" << id;
      res << ",\"ok\":false,\"payload\":{\"code\":\"malformed_policy\",\"message\":\"default missing or invalid\"}}";
      return res.str();
    }

    std::vector<Policy> new_rules;
    auto rules_pos = trimmed.find("\"rules\"");
    if (rules_pos == std::string::npos) {
      std::ostringstream res;
      res << "{\"v\":1";
      if (id >= 0) res << ",\"id\":" << id;
      res << ",\"ok\":false,\"payload\":{\"code\":\"malformed_policy\",\"message\":\"rules array missing\"}}";
      return res.str();
    }

    // Parse rules array objects
    auto arr_start = trimmed.find('[', rules_pos);
    auto arr_end = trimmed.rfind(']');
    if (arr_start != std::string::npos && arr_end != std::string::npos && arr_start < arr_end) {
      std::string arr_str = trimmed.substr(arr_start + 1, arr_end - arr_start - 1);
      std::size_t obj_start = 0;
      while ((obj_start = arr_str.find('{', obj_start)) != std::string::npos) {
        auto obj_end = arr_str.find('}', obj_start);
        if (obj_end == std::string::npos) break;
        std::string obj = arr_str.substr(obj_start, obj_end - obj_start + 1);
        obj_start = obj_end + 1;

        std::string act_str = json_get_string(obj, "action");
        std::string pat = json_get_string(obj, "pattern");
        std::string reas = json_get_string(obj, "reason");

        Decision act = Decision::allow;
        if (!parse_decision(act_str, act) || pat.empty() || reas.empty() || pat.find('.') == std::string::npos) {
          std::ostringstream res;
          res << "{\"v\":1";
          if (id >= 0) res << ",\"id\":" << id;
          res << ",\"ok\":false,\"payload\":{\"code\":\"malformed_policy\",\"message\":\"rule action, pattern, or reason invalid\"}}";
          return res.str();
        }
        new_rules.push_back(Policy{"p_" + std::to_string(new_rules.size() + 1), pat, act, true, reas});
      }
    }

    policy_engine_.set_policies(new_rules, def_decision);
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true}";
    return res.str();
  }

  if (type == "shutdown") {
    shutdown_requested_ = true;
    if (shutdown_callback_) shutdown_callback_();
    std::ostringstream res;
    res << "{\"v\":1";
    if (id >= 0) res << ",\"id\":" << id;
    res << ",\"ok\":true}";
    return res.str();
  }

  std::ostringstream res;
  res << "{\"v\":1";
  if (id >= 0) res << ",\"id\":" << id;
  res << ",\"ok\":false,\"payload\":{\"code\":\"invalid_message\",\"message\":\"unknown command type\"}}";
  return res.str();
}

void IpcServer::run_loop() {
  while (running_ && !shutdown_requested_) {
    if (!step(50)) {
      std::this_thread::yield();
    }
  }
}

} // namespace sentineldns
