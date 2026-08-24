#include "sentineldns/policy_engine.hpp"
#include "sentineldns/resolver.hpp"
#include "sentineldns/threat_engine.hpp"
#include <cassert>
int main() { sentineldns::PolicyEngine policy; sentineldns::Resolver resolver; sentineldns::ThreatEngine threat; sentineldns::QueryContext query{{"example.test"}, "test-client", {}}; assert(!policy.evaluate(query)); assert(resolver.resolve(query).reason == "resolver not implemented"); assert(threat.assess(query).decision == sentineldns::Decision::allow); }
