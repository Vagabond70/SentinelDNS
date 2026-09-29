#pragma once
#include "sentineldns/types.hpp"
#include <cstdint>
#include <string>
#include <vector>
namespace sentineldns {
enum class DnsWireError { none, truncated, malformed_name, not_a_query, missing_question, unsupported_opcode, unsupported_question_count };
struct DnsQuery { std::uint16_t id = 0; std::uint16_t qtype = 1; std::uint16_t qclass = 1; std::string qname; };
struct DnsParseResult { bool ok = false; DnsWireError error = DnsWireError::none; DnsQuery query{}; };
// Parses a DNS packet into a standardized query. The fixed 12-byte header must
// be a standard query (QR clear, opcode 0) with exactly one question. Names
// decode with pointer compression support. This module does no I/O and is not a
// socket or listener adapter.
DnsParseResult parse_query(const std::vector<std::uint8_t>& packet);
// Builds a standard query packet with the recursion-desired flag set.
std::vector<std::uint8_t> encode_query(const DnsQuery& query);
// Serializes a response echoing the query's question. For qtype A each record
// string must be an IPv4 dotted quad, for AAAA an IPv6 address; unparseable
// records are skipped. Other qtypes emit the record bytes verbatim. A BLOCKED
// decision returns REFUSED (rcode 5) with no answers; the exact DNS denial
// wire format remains TODO.
std::vector<std::uint8_t> encode_response(const DnsQuery& query, const DnsResponse& response);
} // namespace sentineldns