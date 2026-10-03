#include "sentineldns/cache.hpp"
#include "sentineldns/configuration.hpp"
#include "sentineldns/dns_server.hpp"
#include "sentineldns/ipc_server.hpp"
#include "sentineldns/policy_engine.hpp"
#include "sentineldns/resolver.hpp"
#include "sentineldns/telemetry.hpp"
#include "sentineldns/threat_engine.hpp"
#include "sentineldns/udp_listener.hpp"
#include <atomic>
#include <chrono>
#include <csignal>
#include <iostream>
#include <string>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace {
std::atomic<bool> g_stop_requested{false};

void signal_handler(int) {
  g_stop_requested = true;
}

unsigned long get_process_id() {
#ifdef _WIN32
  return GetCurrentProcessId();
#else
  return static_cast<unsigned long>(getpid());
#endif
}
} // namespace

int main(int argc, char* argv[]) {
  std::string config_path;
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--config" && i + 1 < argc) {
      config_path = argv[++i];
    }
  }

  if (config_path.empty()) {
    std::cout << "fatal missing --config argument\n";
    return 1;
  }

  sentineldns::CoreConfiguration cfg;
  try {
    sentineldns::FileConfigurationSource src(config_path);
    cfg = src.load();
  } catch (const std::exception& e) {
    std::cout << "fatal failed to load configuration: " << e.what() << "\n";
    return 1;
  }

  std::signal(SIGINT, signal_handler);
  std::signal(SIGTERM, signal_handler);

  sentineldns::PolicyEngine policy;
  sentineldns::MemoryCache cache(cfg.cache.max_entries);
  sentineldns::Resolver resolver(cfg.upstream_dns, cfg.upstream_port);
  sentineldns::ThreatEngine threat;
  sentineldns::MemoryTelemetry telemetry;

  sentineldns::DnsServer server(policy, cache, resolver, threat, telemetry);

  sentineldns::UdpListener udp_listener(server, cfg.listen_address, cfg.listen_port);
  if (!udp_listener.start()) {
    std::cout << "fatal failed to bind DNS listener on " << cfg.listen_address << ":" << cfg.listen_port << "\n";
    return 1;
  }

  std::string sock_path = cfg.ipc.socket_path;
  if (sock_path.empty()) {
    sock_path = "core.sock";
  }

  sentineldns::IpcServer ipc_server(policy, cache, resolver, telemetry, sock_path, []() {
    g_stop_requested = true;
  });

  if (!ipc_server.start()) {
    udp_listener.stop();
    std::cout << "fatal failed to bind IPC socket at " << sock_path << "\n";
    return 1;
  }

  // Print ready <pid> line as required by docs/api/ipc.md contract
  std::cout << "ready " << get_process_id() << std::endl;

  while (!g_stop_requested && ipc_server.is_running() && !ipc_server.is_shutdown_requested()) {
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
  }

  ipc_server.stop();
  udp_listener.stop();
  return 0;
}
