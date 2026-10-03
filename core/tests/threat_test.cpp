#include "sentineldns/threat_engine.hpp"
#include <cassert>
#include <iostream>

namespace {
using namespace sentineldns;

void empty_threat_engine_allows() {
  ThreatEngine engine;
  QueryContext q{DnsQuestion{"good.com"}, "c1", {}};
  auto res = engine.assess(q);
  assert(res.decision == Decision::allow);
}

void threat_rule_matching() {
  ThreatEngine engine({ThreatRule{"malware.example.com", "malware", Decision::block, "known malware"}});
  QueryContext q1{DnsQuestion{"malware.example.com"}, "c1", {}};
  auto res1 = engine.assess(q1);
  assert(res1.decision == Decision::block);
  assert(res1.category == "malware");
  assert(res1.reason == "known malware");

  QueryContext q2{DnsQuestion{"sub.malware.example.com"}, "c1", {}};
  auto res2 = engine.assess(q2);
  assert(res2.decision == Decision::block);

  QueryContext q3{DnsQuestion{"clean.example.com"}, "c1", {}};
  auto res3 = engine.assess(q3);
  assert(res3.decision == Decision::allow);
}

void dynamically_add_threat_rule() {
  ThreatEngine engine;
  engine.add_rule(ThreatRule{"phishing.com", "phishing", Decision::block, "phishing site"});
  QueryContext q{DnsQuestion{"phishing.com"}, "c1", {}};
  auto res = engine.assess(q);
  assert(res.decision == Decision::block);
  assert(res.category == "phishing");
}

} // namespace

int main() {
  empty_threat_engine_allows();
  threat_rule_matching();
  dynamically_add_threat_rule();
  std::cout << "Threat engine unit tests passed.\n";
  return 0;
}
