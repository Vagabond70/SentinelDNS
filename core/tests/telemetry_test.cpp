#include "sentineldns/telemetry.hpp"
#include <cassert>
#include <iostream>

namespace {
using namespace sentineldns;

void memory_telemetry_counters_and_events() {
  MemoryTelemetry telemetry(10);
  auto st = telemetry.stats();
  assert(st.queries_total == 0);
  assert(st.blocked_total == 0);
  assert(st.cache_hits == 0);
  assert(st.cache_misses == 0);

  QueryContext q{DnsQuestion{"example.com", "A"}, "c1", {}};
  DnsResponse r1{Decision::allow, "", DnsAnswer{{"1.2.3.4"}, std::chrono::seconds(60)}};
  telemetry.record(QueryEvent{q, r1, false});
  telemetry.record_cache_miss();

  DnsResponse r2{Decision::block, "blocked policy", DnsAnswer{}};
  telemetry.record(QueryEvent{q, r2, false});

  st = telemetry.stats();
  assert(st.queries_total == 2);
  assert(st.blocked_total == 1);
  assert(st.cache_misses == 1);

  auto events = telemetry.events();
  assert(events.size() == 2);
  assert(events[0].response.decision == Decision::allow);
  assert(events[1].response.decision == Decision::block);
}

void memory_telemetry_ring_buffer_cap() {
  MemoryTelemetry telemetry(2);
  QueryContext q{DnsQuestion{"e.com"}, "c1", {}};
  DnsResponse r{Decision::allow, "", {}};

  telemetry.record(QueryEvent{q, r, false});
  telemetry.record(QueryEvent{q, r, false});
  telemetry.record(QueryEvent{q, r, false});

  assert(telemetry.stats().queries_total == 3);
  assert(telemetry.events().size() == 2);
}

} // namespace

int main() {
  memory_telemetry_counters_and_events();
  memory_telemetry_ring_buffer_cap();
  std::cout << "Telemetry unit tests passed.\n";
  return 0;
}
