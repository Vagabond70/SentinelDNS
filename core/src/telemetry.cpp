#include "sentineldns/telemetry.hpp"

namespace sentineldns {

MemoryTelemetry::MemoryTelemetry(std::size_t max_events) : max_events_(max_events) {}

void MemoryTelemetry::record(const QueryEvent& event) {
  queries_total_++;
  if (event.response.decision == Decision::block) {
    blocked_total_++;
  }

  if (max_events_ == 0) return;

  std::lock_guard<std::mutex> lock(mutex_);
  if (events_.size() >= max_events_) {
    events_.erase(events_.begin());
  }
  events_.push_back(event);
}

void MemoryTelemetry::record_cache_hit() {
  cache_hits_++;
}

void MemoryTelemetry::record_cache_miss() {
  cache_misses_++;
}

void MemoryTelemetry::record_resolver_error() {
  resolver_errors_++;
}

TelemetryStats MemoryTelemetry::stats() const {
  return TelemetryStats{
    queries_total_.load(),
    blocked_total_.load(),
    cache_hits_.load(),
    cache_misses_.load(),
    resolver_errors_.load()
  };
}

std::vector<QueryEvent> MemoryTelemetry::events() const {
  std::lock_guard<std::mutex> lock(mutex_);
  return events_;
}

} // namespace sentineldns
