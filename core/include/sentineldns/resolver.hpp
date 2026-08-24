#pragma once
#include "sentineldns/types.hpp"
namespace sentineldns {
class IResolver { public: virtual ~IResolver() = default; virtual DnsAnswer resolve(const QueryContext&) = 0; };
class Resolver final : public IResolver { public: DnsAnswer resolve(const QueryContext&) override; };
} // namespace sentineldns
