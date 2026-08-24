#include "sentineldns/resolver.hpp"
namespace sentineldns { DnsResponse Resolver::resolve(const QueryContext&) { return {.decision = Decision::allow, .reason = "resolver not implemented", .answers = {}}; } } // TODO: DNS transport
