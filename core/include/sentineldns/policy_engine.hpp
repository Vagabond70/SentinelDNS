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
  explicit PolicyEngine(std::vector<Policy> policies = {});
  PolicyAssessment evaluate(const QueryContext&) const override;
 private:
  std::vector<Policy> policies_;
};
} // namespace sentineldns