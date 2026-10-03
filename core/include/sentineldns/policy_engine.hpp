#pragma once
#include "sentineldns/types.hpp"
#include <vector>
namespace sentineldns {
class IPolicyEngine { public: virtual ~IPolicyEngine() = default; virtual PolicyAssessment evaluate(const QueryContext&) const = 0; };
// Concrete IPolicyEngine. A pattern matches the query domain on exact name or
// as a suffix (pattern equals the domain, or the domain ends in .pattern).
// Among matching enabled policies, the longest (most specific) pattern wins;
// equal-length ties are decided by the first listed policy. No match allows.
// Empty patterns never match. Matching is case-insensitive because DNS names
// are, and a pattern's trailing dot is dropped at construction so a
// fully-qualified rule still matches. The DNS adapter remains responsible for
// validating the domain before evaluation.
class PolicyEngine final : public IPolicyEngine {
 public:
  explicit PolicyEngine(std::vector<Policy> policies = {}, Decision default_decision = Decision::allow);
  PolicyAssessment evaluate(const QueryContext&) const override;
  void set_policies(std::vector<Policy> policies, Decision default_decision = Decision::allow);
  Decision default_decision() const { return default_decision_; }
  const std::vector<Policy>& policies() const { return policies_; }
 private:
  std::vector<Policy> policies_;
  Decision default_decision_ = Decision::allow;
};
} // namespace sentineldns