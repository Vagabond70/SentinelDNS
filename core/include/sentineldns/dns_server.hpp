#pragma once
#include "sentineldns/cache.hpp"
#include "sentineldns/policy_engine.hpp"
#include "sentineldns/resolver.hpp"
#include "sentineldns/telemetry.hpp"
#include "sentineldns/threat_engine.hpp"
namespace sentineldns {
class DnsServer { public: DnsServer(IPolicyEngine&, ICache&, IResolver&, IThreatEngine&, ITelemetry&); DnsResponse handle(const QueryContext&); private: IPolicyEngine& policy_; ICache& cache_; IResolver& resolver_; IThreatEngine& threat_; ITelemetry& telemetry_; };
} // namespace sentineldns
