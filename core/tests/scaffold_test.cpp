#include "sentineldns/dns_server.hpp"
#include <cassert>

namespace {
using namespace sentineldns;
struct Policy final : IPolicyEngine { PolicyAssessment result{}; int calls = 0; PolicyAssessment evaluate(const QueryContext&) const override { return result; } };
struct Threat final : IThreatEngine { ThreatAssessment result{}; int calls = 0; ThreatAssessment assess(const QueryContext&) const override { return result; } };
struct Cache final : ICache { std::optional<DnsAnswer> hit; int gets = 0; int puts = 0; std::optional<DnsAnswer> get(const DnsQuestion&) override { ++gets; return hit; } void put(const DnsQuestion&, const DnsAnswer&) override { ++puts; } void flush() override {} };
struct Resolver final : IResolver { int calls = 0; DnsAnswer resolve(const QueryContext&) override { ++calls; return {{"203.0.113.7"}, std::chrono::seconds{60}}; } };
struct Telemetry final : ITelemetry { int calls = 0; void record(const QueryEvent&) override { ++calls; } };

void policy_denial_prevents_resolution() {
  Policy policy; policy.result = {Decision::block, "policy denied"}; Threat threat; Cache cache; Resolver resolver; Telemetry telemetry;
  DnsServer server(policy, cache, resolver, threat, telemetry);
  const auto response = server.handle({{"blocked.test"}, "test-client", {}});
  assert(response.decision == Decision::block && resolver.calls == 0 && cache.gets == 0 && cache.puts == 0);
}
void threat_denial_prevents_resolution() {
  Policy policy; Threat threat; threat.result = {Decision::block, "malware", "threat denied"}; Cache cache; Resolver resolver; Telemetry telemetry;
  DnsServer server(policy, cache, resolver, threat, telemetry);
  const auto response = server.handle({{"malware.test"}, "test-client", {}});
  assert(response.decision == Decision::block && resolver.calls == 0 && cache.gets == 0 && cache.puts == 0);
}
void cache_cannot_override_security_decision() {
  Policy policy; policy.result = {Decision::block, "policy denied"}; Threat threat; Cache cache; cache.hit = DnsAnswer{{"198.51.100.9"}, std::chrono::seconds{60}}; Resolver resolver; Telemetry telemetry;
  DnsServer server(policy, cache, resolver, threat, telemetry);
  assert(server.handle({{"blocked.test"}, "test-client", {}}).decision == Decision::block);
  assert(cache.gets == 0 && resolver.calls == 0);
}
void blocked_responses_are_not_cached_as_answers() {
  Policy policy; Threat threat; threat.result = {Decision::block, "malware", "threat denied"}; Cache cache; Resolver resolver; Telemetry telemetry;
  DnsServer server(policy, cache, resolver, threat, telemetry);
  server.handle({{"malware.test"}, "test-client", {}});
  assert(cache.puts == 0);
}
}

int main() { policy_denial_prevents_resolution(); threat_denial_prevents_resolution(); cache_cannot_override_security_decision(); blocked_responses_are_not_cached_as_answers(); }
