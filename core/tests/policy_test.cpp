#include "sentineldns/policy_engine.hpp"
#include <cassert>
#include <string>
#include <vector>

namespace {
using namespace sentineldns;

QueryContext query(std::string domain) { return QueryContext{DnsQuestion{std::move(domain)}, "test-client", {}}; }
Policy rule(std::string id, std::string pattern, Decision decision, bool enabled = true) {
  return Policy{std::move(id), std::move(pattern), decision, enabled};
}

void no_policies_allows() {
  PolicyEngine engine;
  const auto result = engine.evaluate(query("example.test"));
  assert(result.decision == Decision::allow);
}

void exact_match_blocks() {
  PolicyEngine engine({rule("p1", "evil.test", Decision::block)});
  assert(engine.evaluate(query("evil.test")).decision == Decision::block);
}

void unrelated_domain_allows() {
  PolicyEngine engine({rule("p1", "evil.test", Decision::block)});
  assert(engine.evaluate(query("good.test")).decision == Decision::allow);
}

void suffix_match_covers_subdomains() {
  PolicyEngine engine({rule("p1", "evil.test", Decision::block)});
  assert(engine.evaluate(query("a.evil.test")).decision == Decision::block);
  assert(engine.evaluate(query("deep.b.evil.test")).decision == Decision::block);
}

void suffix_does_not_match_unrelated_domains() {
  PolicyEngine engine({rule("p1", "til.test", Decision::block)});
  assert(engine.evaluate(query("evil.test")).decision == Decision::allow);
}

void allow_over_block_by_specificity() {
  PolicyEngine engine({rule("block", "evil.test", Decision::block), rule("allow", "safe.evil.test", Decision::allow)});
  assert(engine.evaluate(query("evil.test")).decision == Decision::block);
  assert(engine.evaluate(query("other.evil.test")).decision == Decision::block);
  assert(engine.evaluate(query("safe.evil.test")).decision == Decision::allow);
}

void most_specific_pattern_wins() {
  PolicyEngine engine({rule("p1", "test", Decision::block), rule("p2", "sub.example.test", Decision::observe)});
  assert(engine.evaluate(query("example.test")).decision == Decision::block);
  assert(engine.evaluate(query("sub.example.test")).decision == Decision::observe);
}

void disabled_rules_are_ignored() {
  PolicyEngine engine({rule("p1", "evil.test", Decision::block, false)});
  assert(engine.evaluate(query("evil.test")).decision == Decision::allow);
}

void first_listed_rule_wins_ties() {
  PolicyEngine engine({rule("p1", "evil.test", Decision::block), rule("p2", "evil.test", Decision::allow)});
  assert(engine.evaluate(query("evil.test")).decision == Decision::block);
}

void empty_pattern_never_matches() {
  PolicyEngine engine({rule("p1", "", Decision::block)});
  assert(engine.evaluate(query("anything.test")).decision == Decision::allow);
}

void reason_identifies_deciding_policy() {
  PolicyEngine engine({rule("policy-7", "evil.test", Decision::block)});
  const auto result = engine.evaluate(query("a.evil.test"));
  assert(result.decision == Decision::block);
  assert(result.reason.find("policy-7") != std::string::npos);
}
}

int main() {
  no_policies_allows();
  exact_match_blocks();
  unrelated_domain_allows();
  suffix_match_covers_subdomains();
  suffix_does_not_match_unrelated_domains();
  allow_over_block_by_specificity();
  most_specific_pattern_wins();
  disabled_rules_are_ignored();
  first_listed_rule_wins_ties();
  empty_pattern_never_matches();
  reason_identifies_deciding_policy();
}