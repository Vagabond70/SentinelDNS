#pragma once
#include "sentineldns/types.hpp"
namespace sentineldns {
class IPolicyEngine { public: virtual ~IPolicyEngine() = default; virtual PolicyAssessment evaluate(const QueryContext&) const = 0; };
class PolicyEngine final : public IPolicyEngine { public: PolicyAssessment evaluate(const QueryContext&) const override; };
} // namespace sentineldns
