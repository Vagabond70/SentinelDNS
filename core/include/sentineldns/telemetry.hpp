#pragma once
#include "sentineldns/types.hpp"
namespace sentineldns {
struct QueryEvent { QueryContext query; DnsResponse response; };
class ITelemetry { public: virtual ~ITelemetry() = default; virtual void record(const QueryEvent&) = 0; };
class NullTelemetry final : public ITelemetry { public: void record(const QueryEvent&) override {} };
} // namespace sentineldns
