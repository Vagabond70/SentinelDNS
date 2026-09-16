#include "sentineldns/policy_engine.hpp"
#include <string>
#include <utility>
namespace sentineldns {

namespace {
bool matches(const std::string& pattern, const std::string& domain) {
  if (pattern.empty()) return false;
  if (domain == pattern) return true;
  if (domain.size() <= pattern.size()) return false;
  const auto dot = domain.size() - pattern.size() - 1;
  return domain[dot] == '.' && domain.compare(dot + 1, pattern.size(), pattern) == 0;
}

std::string describe(const Policy& policy) {
  return policy.id.empty() ? policy.pattern : policy.id;
}
} // namespace

PolicyEngine::PolicyEngine(std::vector<Policy> policies) : policies_(std::move(policies)) {}

PolicyAssessment PolicyEngine::evaluate(const QueryContext& query) const {
  const auto& domain = query.question.domain;
  const Policy* best = nullptr;
  std::size_t best_len = 0;
  for (const auto& policy : policies_) {
    if (!policy.enabled || matches(policy.pattern, domain) == false) continue;
    if (policy.pattern.size() > best_len) { best = &policy; best_len = policy.pattern.size(); }
  }
  if (best == nullptr) return {};
  return {best->decision, "policy " + describe(*best)};
}
} // namespace sentineldns