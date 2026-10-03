#pragma once
#include "sentineldns/types.hpp"
#include <chrono>
#include <string>

namespace sentineldns {

class IResolver {
 public:
  virtual ~IResolver() = default;
  virtual DnsAnswer resolve(const QueryContext&) = 0;
};

class Resolver final : public IResolver {
 public:
  explicit Resolver(std::string upstream_address = "1.1.1.1", unsigned short upstream_port = 53,
                    std::chrono::milliseconds timeout = std::chrono::milliseconds(2000), int max_retries = 2);

  DnsAnswer resolve(const QueryContext& query) override;

  const std::string& upstream_address() const { return upstream_address_; }
  unsigned short upstream_port() const { return upstream_port_; }

  // Probes an upstream resolver for reachability and round-trip time.
  bool probe(const std::string& address, unsigned short port, long long& rtt_ms, std::string& error_msg);

 private:
  std::string upstream_address_;
  unsigned short upstream_port_;
  std::chrono::milliseconds timeout_;
  int max_retries_;
};

} // namespace sentineldns
