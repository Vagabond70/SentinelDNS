#pragma once
#include "sentineldns/types.hpp"
#include <optional>
namespace sentineldns {
class ICache { public: virtual ~ICache() = default; virtual std::optional<DnsResponse> get(const DnsQuestion&) = 0; virtual void put(const DnsQuestion&, const DnsResponse&) = 0; virtual void flush() = 0; };
} // namespace sentineldns
