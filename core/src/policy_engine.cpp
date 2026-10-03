#include "sentineldns/policy_engine.hpp"
#include <cctype>
#include <string>
#include <string_view>
#include <utility>
namespace sentineldns {

namespace {
char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

// Patterns are user-authored and may be written fully qualified. The wire form
// never carries a trailing dot, so keeping one would leave the rule dead.
std::string strip_trailing_dots(std::string_view pattern) {
  std::size_t end = pattern.size();
  while (end > 0 && pattern[end - 1] == '.') --end;
  return std::string(pattern.substr(0, end));
}

// DNS names are case-insensitive (RFC 1035 2.3.3). Comparing case-sensitively
// would let ADS.EXAMPLE.COM slip past a rule for ads.example.com.
bool equals_ignore_case(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return true;
}

bool matches(const std::string& pattern, std::string_view domain) {
  if (pattern.empty() || domain.empty()) return false;
  if (equals_ignore_case(domain, pattern)) return true;
  if (domain.size() <= pattern.size()) return false;
  const auto dot = domain.size() - pattern.size() - 1;
  if (domain[dot] != '.') return false;
  return equals_ignore_case(domain.substr(dot + 1), pattern);
}

std::string describe(const Policy& policy) {
  return policy.id.empty() ? policy.pattern : policy.id;
}
} // namespace

PolicyEngine::PolicyEngine(std::vector<Policy> policies, Decision default_decision)
    : default_decision_(default_decision) {
  set_policies(std::move(policies), default_decision);
}

void PolicyEngine::set_policies(std::vector<Policy> policies, Decision default_decision) {
  policies_ = std::move(policies);
  default_decision_ = default_decision;
  for (auto& policy : policies_) policy.pattern = strip_trailing_dots(policy.pattern);
}

PolicyAssessment PolicyEngine::evaluate(const QueryContext& query) const {
  const auto& domain = query.question.domain;
  const Policy* best = nullptr;
  std::size_t best_len = 0;
  for (const auto& policy : policies_) {
    if (!policy.enabled || matches(policy.pattern, domain) == false) continue;
    if (policy.pattern.size() > best_len) { best = &policy; best_len = policy.pattern.size(); }
  }
  if (best == nullptr) {
    if (default_decision_ == Decision::block) return {Decision::block, "default block"};
    return {default_decision_, ""};
  }
  std::string reason = !best->reason.empty() ? best->reason : ("policy " + describe(*best));
  return {best->decision, std::move(reason)};
}
} // namespace sentineldns