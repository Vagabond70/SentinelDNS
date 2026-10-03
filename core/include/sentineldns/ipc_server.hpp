#pragma once
#include "sentineldns/cache.hpp"
#include "sentineldns/policy_engine.hpp"
#include "sentineldns/resolver.hpp"
#include "sentineldns/telemetry.hpp"
#include <atomic>
#include <chrono>
#include <functional>
#include <string>
#include <thread>

namespace sentineldns {

class IpcServer {
 public:
  IpcServer(PolicyEngine& policy_engine, ICache& cache, Resolver& resolver, ITelemetry& telemetry,
            std::string socket_path, std::function<void()> shutdown_callback = nullptr);
  ~IpcServer();

  bool start();
  void stop();
  bool is_running() const { return running_; }
  bool is_shutdown_requested() const { return shutdown_requested_; }

  bool step(int timeout_ms = 50);

 private:
  void run_loop();
  void handle_connection(std::uintptr_t client_handle);
  std::string handle_request(const std::string& json_line, bool& handshaked);

  PolicyEngine& policy_engine_;
  ICache& cache_;
  Resolver& resolver_;
  ITelemetry& telemetry_;
  std::string socket_path_;
  std::function<void()> shutdown_callback_;
  std::atomic<bool> running_{false};
  std::atomic<bool> shutdown_requested_{false};
  std::thread worker_;
  std::uintptr_t listen_handle_{~static_cast<std::uintptr_t>(0)};
  std::chrono::steady_clock::time_point start_time_;
};

} // namespace sentineldns
