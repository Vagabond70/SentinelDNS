#pragma once
#include "sentineldns/dns_server.hpp"
#include <atomic>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

namespace sentineldns {

class UdpListener {
 public:
  UdpListener(DnsServer& server, std::string listen_address, unsigned short listen_port);
  ~UdpListener();

  // Binds the socket and starts background worker thread. Returns true on success.
  bool start();
  // Stops the worker thread and closes socket.
  void stop();
  bool is_running() const { return running_; }

  // Process a single UDP packet if available within timeout_ms. Returns true if a packet was handled.
  bool step(int timeout_ms = 100);

 private:
  void run_loop();
  void process_one_packet();

  DnsServer& server_;
  std::string listen_address_;
  unsigned short listen_port_;
  std::atomic<bool> running_{false};
  std::thread worker_;
  std::uintptr_t socket_handle_{~static_cast<std::uintptr_t>(0)};
};

} // namespace sentineldns
