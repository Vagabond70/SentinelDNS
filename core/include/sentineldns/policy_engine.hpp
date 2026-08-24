#pragma once
#include "sentineldns/types.hpp"
#include <optional>
namespace sentineldns {
class IPolicyEngine { public: virtual ~IPolicyEngine() = default; virtual std::optional<DnsResponse> evaluate(const QueryContext&) const = 0; };
class PolicyEngine final : public IPolicyEngine { public: std::optional<DnsResponse> evaluate(const QueryContext&) const override; };
} // namespace sentineldns
