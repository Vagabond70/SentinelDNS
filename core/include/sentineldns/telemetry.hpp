#pragma once
#include "sentineldns/types.hpp"
#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <vector>

namespace sentineldns {

struct QueryEvent {
  QueryContext query;
  DnsResponse response;
  bool is_cache_hit = false;
};

struct TelemetryStats {
  std::uint64_t queries_total = 0;
  std::uint64_t blocked_total = 0;
  std::uint64_t cache_hits = 0;
  std::uint64_t cache_misses = 0;
  std::uint64_t resolver_errors = 0;
};

class ITelemetry {
 public:
  virtual ~ITelemetry() = default;
  virtual void record(const QueryEvent&) = 0;
  virtual void record_cache_hit() {}
  virtual void record_cache_miss() {}
  virtual void record_resolver_error() {}
};

class NullTelemetry final : public ITelemetry {
 public:
  void record(const QueryEvent&) override {}
};

class MemoryTelemetry final : public ITelemetry {
 public:
  explicit MemoryTelemetry(std::size_t max_events = 100);

  void record(const QueryEvent& event) override;
  void record_cache_hit() override;
  void record_cache_miss() override;
  void record_resolver_error() override;

  TelemetryStats stats() const;
  std::vector<QueryEvent> events() const;

 private:
  std::size_t max_events_;
  std::atomic<std::uint64_t> queries_total_{0};
  std::atomic<std::uint64_t> blocked_total_{0};
  std::atomic<std::uint64_t> cache_hits_{0};
  std::atomic<std::uint64_t> cache_misses_{0};
  std::atomic<std::uint64_t> resolver_errors_{0};

  mutable std::mutex mutex_;
  std::vector<QueryEvent> events_;
};

} // namespace sentineldns
