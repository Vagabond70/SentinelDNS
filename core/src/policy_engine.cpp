#include "sentineldns/policy_engine.hpp"
namespace sentineldns { std::optional<DnsResponse> PolicyEngine::evaluate(const QueryContext&) const { return std::nullopt; } } // TODO: policy matching
