#include "sentineldns/policy_engine.hpp"
#include <cassert>
#include <string>
#include <vector>

namespace {
using namespace sentineldns;

QueryContext query(std::string domain) { return QueryContext{DnsQuestion{std::move(domain)}, "test-client", {}}; }
Policy rule(std::string id, std::string pattern, Decision decision, bool enabled = true) {
  return Policy{std::move(id), std::move(pattern), decision, enabled, {}};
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

void matching_ignores_case() {
  PolicyEngine engine({rule("p1", "ads.example.test", Decision::block)});
  assert(engine.evaluate(query("ADS.EXAMPLE.TEST")).decision == Decision::block);
  assert(engine.evaluate(query("Ads.Example.Test")).decision == Decision::block);
  assert(engine.evaluate(query("ads.example.test")).decision == Decision::block);
  assert(engine.evaluate(query("ADS.EXAMPLE.TEST")).decision != Decision::allow);
}

void case_insensitive_suffix_matching() {
  PolicyEngine engine({rule("p1", "evil.test", Decision::block)});
  assert(engine.evaluate(query("A.EVIL.TEST")).decision == Decision::block);
  assert(engine.evaluate(query("deep.B.Evil.Test")).decision == Decision::block);
}

void fully_qualified_pattern_still_matches() {
  PolicyEngine engine({rule("p1", "ads.example.test.", Decision::block)});
  assert(engine.evaluate(query("ads.example.test")).decision == Decision::block);
  assert(engine.evaluate(query("x.ads.example.test")).decision == Decision::block);
}

void pattern_of_only_dots_never_matches() {
  PolicyEngine engine({rule("p1", ".", Decision::block)});
  assert(engine.evaluate(query("anything.test")).decision == Decision::allow);
}

void case_variants_still_respect_specificity() {
  PolicyEngine engine({rule("block", "evil.test", Decision::block), rule("allow", "safe.evil.test", Decision::allow)});
  assert(engine.evaluate(query("SAFE.EVIL.TEST")).decision == Decision::allow);
  assert(engine.evaluate(query("other.EVIL.TEST")).decision == Decision::block);
}

void configurable_default_block() {
  PolicyEngine engine({}, Decision::block);
  assert(engine.evaluate(query("unmatched.test")).decision == Decision::block);
  assert(engine.evaluate(query("unmatched.test")).reason == "default block");
}

void rule_reason_carried_in_assessment() {
  Policy rule_with_reason{"p1", "study.test", Decision::allow, true, "Study site for math"};
  PolicyEngine engine({rule_with_reason}, Decision::block);
  const auto res = engine.evaluate(query("study.test"));
  assert(res.decision == Decision::allow);
  assert(res.reason == "Study site for math");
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
  matching_ignores_case();
  case_insensitive_suffix_matching();
  fully_qualified_pattern_still_matches();
  pattern_of_only_dots_never_matches();
  case_variants_still_respect_specificity();
  configurable_default_block();
  rule_reason_carried_in_assessment();
}