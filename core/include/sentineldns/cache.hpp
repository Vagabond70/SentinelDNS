#pragma once
#include "sentineldns/types.hpp"
#include <optional>
namespace sentineldns {
// Stores only upstream DNS answers. Implementations enforce the answer TTL and
// must never store policy or threat decisions. A future decision cache is a
// separate abstraction.
class ICache { public: virtual ~ICache() = default; virtual std::optional<DnsAnswer> get(const DnsQuestion&) = 0; virtual void put(const DnsQuestion&, const DnsAnswer&) = 0; virtual void flush() = 0; };
} // namespace sentineldns
