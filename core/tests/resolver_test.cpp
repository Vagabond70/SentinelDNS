#include "sentineldns/resolver.hpp"
#include <cassert>
#include <iostream>

namespace {
using namespace sentineldns;

void resolver_default_initialization() {
  Resolver resolver("1.1.1.1", 53);
  assert(resolver.upstream_address() == "1.1.1.1");
  assert(resolver.upstream_port() == 53);
}

void resolver_unreachable_upstream_returns_empty_answer() {
  Resolver resolver("127.0.0.1", 59999, std::chrono::milliseconds(50), 0);
  QueryContext q{DnsQuestion{"example.com", "A"}, "client-1", {}};
  DnsAnswer ans = resolver.resolve(q);
  assert(ans.records.empty());
}

void resolver_probe_unreachable_upstream() {
  Resolver resolver("127.0.0.1", 59999, std::chrono::milliseconds(50), 0);
  long long rtt_ms = 0;
  std::string err;
  bool ok = resolver.probe("127.0.0.1", 59999, rtt_ms, err);
  assert(!ok);
  assert(err == "timeout");
}

} // namespace

int main() {
  resolver_default_initialization();
  resolver_unreachable_upstream_returns_empty_answer();
  resolver_probe_unreachable_upstream();
  std::cout << "Resolver unit tests passed.\n";
  return 0;
}
