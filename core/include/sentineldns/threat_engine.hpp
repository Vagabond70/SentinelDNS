#pragma once
#include "sentineldns/types.hpp"
namespace sentineldns {
class IThreatEngine { public: virtual ~IThreatEngine() = default; virtual ThreatAssessment assess(const QueryContext&) const = 0; };
class ThreatEngine final : public IThreatEngine { public: ThreatAssessment assess(const QueryContext&) const override; };
} // namespace sentineldns
