#include "sentineldns/cache.hpp"
#include <cassert>
#include <chrono>
#include <string>

namespace {
using namespace sentineldns;
using Clock = MemoryCache::Clock;

struct FakeClock {
  Clock::time_point now{};
  Clock::time_point operator()() const { return now; }
};

DnsAnswer answer(std::chrono::seconds ttl, std::string ip = "203.0.113.1") {
  return DnsAnswer{std::vector<std::string>{std::move(ip)}, ttl};
}

bool sameAnswer(const DnsAnswer& a, const DnsAnswer& b) {
  return a.ttl == b.ttl && a.records == b.records;
}

void empty_returns_miss() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  assert(!cache.get(DnsQuestion{"example.test"}));
}

void hit_after_put() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  const auto expected = answer(std::chrono::seconds{60});
  cache.put(DnsQuestion{"example.test"}, expected);
  const auto got = cache.get(DnsQuestion{"example.test"});
  assert(got.has_value());
  assert(sameAnswer(*got, expected));
}

void expiry_returns_miss() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  cache.put(DnsQuestion{"example.test"}, answer(std::chrono::seconds{60}));
  assert(cache.get(DnsQuestion{"example.test"}).has_value());
  clock.now += std::chrono::seconds{60};
  assert(!cache.get(DnsQuestion{"example.test"}).has_value());
}

void non_positive_ttl_is_not_cached() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  cache.put(DnsQuestion{"example.test"}, answer(std::chrono::seconds{0}));
  cache.put(DnsQuestion{"other.test"}, answer(std::chrono::seconds{-1}));
  assert(cache.size() == 0);
  assert(!cache.get(DnsQuestion{"example.test"}).has_value());
  assert(!cache.get(DnsQuestion{"other.test"}).has_value());
}

void flush_clears_everything() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  cache.put(DnsQuestion{"example.test"}, answer(std::chrono::seconds{60}));
  cache.put(DnsQuestion{"other.test"}, answer(std::chrono::seconds{60}));
  cache.flush();
  assert(cache.size() == 0);
  assert(!cache.get(DnsQuestion{"example.test"}).has_value());
  assert(!cache.get(DnsQuestion{"other.test"}).has_value());
}

void evicts_oldest_when_full() {
  FakeClock clock;
  MemoryCache cache(2, std::ref(clock));
  cache.put(DnsQuestion{"a.test"}, answer(std::chrono::seconds{300}));
  cache.put(DnsQuestion{"b.test"}, answer(std::chrono::seconds{300}));
  cache.put(DnsQuestion{"c.test"}, answer(std::chrono::seconds{300}));
  assert(cache.size() == 2);
  assert(!cache.get(DnsQuestion{"a.test"}).has_value());
  assert(cache.get(DnsQuestion{"b.test"}).has_value());
  assert(cache.get(DnsQuestion{"c.test"}).has_value());
}

void evicts_expired_before_oldest() {
  FakeClock clock;
  MemoryCache cache(2, std::ref(clock));
  cache.put(DnsQuestion{"a.test"}, answer(std::chrono::seconds{10}));
  cache.put(DnsQuestion{"b.test"}, answer(std::chrono::seconds{300}));
  clock.now += std::chrono::seconds{11};
  cache.put(DnsQuestion{"c.test"}, answer(std::chrono::seconds{300}));
  assert(cache.size() == 2);
  assert(!cache.get(DnsQuestion{"a.test"}).has_value());
  assert(cache.get(DnsQuestion{"b.test"}).has_value());
  assert(cache.get(DnsQuestion{"c.test"}).has_value());
}

void record_type_is_part_of_the_key() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  cache.put(DnsQuestion{"example.test", "AAAA"}, answer(std::chrono::seconds{60}));
  assert(!cache.get(DnsQuestion{"example.test", "A"}).has_value());
  assert(cache.get(DnsQuestion{"example.test", "AAAA"}).has_value());
}

void put_replaces_existing_entry_and_extends_ttl() {
  FakeClock clock;
  MemoryCache cache(4, std::ref(clock));
  cache.put(DnsQuestion{"example.test"}, answer(std::chrono::seconds{60}, "192.0.2.1"));
  cache.put(DnsQuestion{"example.test"}, answer(std::chrono::seconds{120}, "192.0.2.2"));
  const auto got = cache.get(DnsQuestion{"example.test"});
  assert(got.has_value());
  assert(got->records == std::vector<std::string>{"192.0.2.2"});
  assert(cache.size() == 1);
  clock.now += std::chrono::seconds{61};
  assert(cache.get(DnsQuestion{"example.test"}).has_value());
}
}

int main() {
  empty_returns_miss();
  hit_after_put();
  expiry_returns_miss();
  non_positive_ttl_is_not_cached();
  flush_clears_everything();
  evicts_oldest_when_full();
  evicts_expired_before_oldest();
  record_type_is_part_of_the_key();
  put_replaces_existing_entry_and_extends_ttl();
}