#include "sentineldns/dns_wire.hpp"
#include <cstddef>
#include <cctype>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>
namespace sentineldns {

namespace {
constexpr std::uint16_t kHeaderSize = 12;
constexpr std::uint16_t kTypeA = 1;
constexpr std::uint16_t kTypeAAAA = 28;
constexpr std::uint16_t kFlagQR = 0x8000;
constexpr std::uint16_t kFlagRA = 0x0080;
constexpr std::uint16_t kFlagRD = 0x0100;
constexpr std::uint16_t kRcodeREFUSED = 5;

std::uint16_t read_u16(const std::vector<std::uint8_t>& packet, std::size_t offset) {
  return static_cast<std::uint16_t>((packet[offset] << 8) | packet[offset + 1]);
}
void write_u16(std::vector<std::uint8_t>& out, std::uint16_t value) {
  out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
  out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}
void write_u32(std::vector<std::uint8_t>& out, std::uint32_t value) {
  out.push_back(static_cast<std::uint8_t>((value >> 24) & 0xFF));
  out.push_back(static_cast<std::uint8_t>((value >> 16) & 0xFF));
  out.push_back(static_cast<std::uint8_t>((value >> 8) & 0xFF));
  out.push_back(static_cast<std::uint8_t>(value & 0xFF));
}

// Decodes a domain name starting at `offset`, handling 0xC0 compression
// pointers (limited hops). On success returns the name and the offset just
// past the name in the original message. Returns {false} on malformed input.
struct DecodedName { bool ok = false; std::string name; std::size_t next = 0; };
DecodedName decode_name(const std::vector<std::uint8_t>& packet, std::size_t offset) {
  std::string name;
  std::size_t cursor = offset;
  std::size_t next = 0;
  std::size_t hops = 0;
  bool jumped = false;
  while (true) {
    if (++hops > 64) return {};
    if (cursor >= packet.size()) return {};
    const auto length = packet[cursor];
    if ((length & 0xC0) == 0xC0) {
      if (cursor + 1 >= packet.size()) return {};
      const std::size_t target = ((length & 0x3F) << 8) | packet[cursor + 1];
      if (target >= packet.size()) return {};
      // RFC 1035 4.1.4: a pointer must reference an earlier occurrence of the
      // name. Offsets below the fixed header are the transaction ID and counts,
      // never a name, so a pointer there is malformed too.
      if (target < kHeaderSize || target >= cursor) return {};
      if (!jumped) next = cursor + 2; // name ends right after this pointer
      cursor = target;
      jumped = true;
      continue;
    }
    if ((length & 0xC0) != 0) return {};
    if (length > 63) return {};
    if (length == 0) {
      if (!jumped) next = cursor + 1;
      break;
    }
    if (static_cast<std::size_t>(length) + 1 > packet.size() - cursor) return {};
    if (!name.empty()) name.push_back('.');
    for (std::uint8_t i = 0; i < length; ++i) name.push_back(static_cast<char>(packet[cursor + 1 + i]));
    cursor += 1 + length; // advance whether or not we arrived via a pointer
    if (name.size() > 253) return {};
  }
  return {true, name, next};
}

std::vector<std::uint8_t> encode_name(const std::string& name) {
  std::vector<std::uint8_t> out;
  std::size_t start = 0;
  while (true) {
    auto dot = name.find('.', start);
    auto label_len = dot == std::string::npos ? name.size() - start : dot - start;
    if (label_len == 0 || label_len > 63) return {};
    out.push_back(static_cast<std::uint8_t>(label_len));
    for (std::size_t i = 0; i < label_len; ++i) out.push_back(static_cast<std::uint8_t>(name[start + i]));
    if (dot == std::string::npos) break;
    start = dot + 1;
  }
  out.push_back(0);
  return out;
}

std::vector<std::uint8_t> parse_ipv4(const std::string& s) {
  std::vector<std::uint8_t> out;
  std::size_t start = 0;
  for (int part = 0; part < 4; ++part) {
    auto dot = s.find('.', start);
    auto end = part == 3 ? s.size() : dot;
    if (part < 3 && dot == std::string::npos) return {};
    auto token = s.substr(start, end - start);
    if (token.empty() || token.size() > 3) return {};
    int value = 0;
    for (char c : token) {
      if (!std::isdigit(static_cast<unsigned char>(c))) return {};
      value = value * 10 + (c - '0');
    }
    if (value > 255) return {};
    // Reject any leading zero: "01" is ambiguous (octal-looking) and is a
    // standard way to smuggle a second textual form of the same address.
    if (token.size() > 1 && token[0] == '0') return {};
    out.push_back(static_cast<std::uint8_t>(value));
    if (part < 3) start = dot + 1;
  }
  return out;
}

bool parse_hex_group(const std::string& token, std::uint16_t& value) {
  if (token.empty() || token.size() > 4) return false;
  value = 0;
  for (char c : token) {
    int digit = -1;
    if (c >= '0' && c <= '9') digit = c - '0';
    else if (c >= 'a' && c <= 'f') digit = c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') digit = c - 'A' + 10;
    else return false;
    value = static_cast<std::uint16_t>((value << 4) | digit);
  }
  return true;
}

std::size_t count_groups(const std::string& part, std::vector<std::uint16_t>& groups) {
  if (part.empty()) return 0;
  std::size_t start = 0;
  while (true) {
    auto colon = part.find(':', start);
    auto token = part.substr(start, colon == std::string::npos ? std::string::npos : colon - start);
    std::uint16_t value = 0;
    if (!parse_hex_group(token, value)) return 1; // > 0 signals failure
    groups.push_back(value);
    if (colon == std::string::npos) break;
    start = colon + 1;
  }
  return 0;
}

std::vector<std::uint8_t> parse_ipv6(const std::string& s) {
  if (s.find(' ') != std::string::npos) return {};
  auto double_colon = s.find("::");
  std::string left = double_colon == std::string::npos ? s : s.substr(0, double_colon);
  std::string right = double_colon == std::string::npos ? std::string() : s.substr(double_colon + 2);
  std::vector<std::uint16_t> lgroups, rgroups;
  if (count_groups(left, lgroups)) return {};
  if (count_groups(right, rgroups)) return {};
  if (double_colon == std::string::npos) {
    if (lgroups.size() != 8) return {};
  } else {
    if (lgroups.size() + rgroups.size() > 7) return {};
  }
  if (lgroups.size() + rgroups.size() > 8) return {};
  std::vector<std::uint8_t> out;
  for (auto value : lgroups) write_u16(out, value);
  for (std::size_t i = lgroups.size(); i + rgroups.size() < 8; ++i) write_u16(out, 0);
  for (auto value : rgroups) write_u16(out, value);
  return out;
}
} // namespace

DnsParseResult parse_query(const std::vector<std::uint8_t>& packet) {
  DnsParseResult result;
  if (packet.size() < kHeaderSize) { result.error = DnsWireError::truncated; return result; }
  const auto id = read_u16(packet, 0);
  const auto flags = read_u16(packet, 2);
  const auto opcode = static_cast<std::uint16_t>((flags >> 11) & 0xF);
  const auto qdcount = read_u16(packet, 4);
  if ((flags & kFlagQR) != 0) { result.error = DnsWireError::not_a_query; return result; }
  if (opcode != 0) { result.error = DnsWireError::unsupported_opcode; return result; }
  if (qdcount == 0) { result.error = DnsWireError::missing_question; return result; }
  // This resolver answers exactly one question; answering a partial packet
  // would silently drop questions the client believes were asked.
  if (qdcount != 1) { result.error = DnsWireError::unsupported_question_count; return result; }

  const auto decoded = decode_name(packet, kHeaderSize);
  if (!decoded.ok) { result.error = DnsWireError::malformed_name; return result; }
  if (decoded.next + 4 > packet.size()) { result.error = DnsWireError::truncated; return result; }

  result.query.id = id;
  result.query.qname = decoded.name;
  result.query.qtype = read_u16(packet, decoded.next);
  result.query.qclass = read_u16(packet, decoded.next + 2);
  result.ok = true;
  return result;
}

std::vector<std::uint8_t> encode_query(const DnsQuery& query) {
  std::vector<std::uint8_t> out;
  write_u16(out, query.id);
  write_u16(out, kFlagRD);
  write_u16(out, 1); // qdcount
  write_u16(out, 0); // ancount
  write_u16(out, 0); // nscount
  write_u16(out, 0); // arcount
  auto name = encode_name(query.qname);
  if (name.empty()) return {};
  out.insert(out.end(), name.begin(), name.end());
  write_u16(out, query.qtype);
  write_u16(out, query.qclass);
  return out;
}

namespace {
std::vector<std::uint8_t> encode_rdata(const DnsQuery& query, const std::string& record) {
  if (query.qtype == kTypeA) return parse_ipv4(record);
  if (query.qtype == kTypeAAAA) return parse_ipv6(record);
  return std::vector<std::uint8_t>(record.begin(), record.end());
}
} // namespace

std::vector<std::uint8_t> encode_response(const DnsQuery& query, const DnsResponse& response) {
  std::vector<std::uint8_t> out;
  const auto blocked = response.decision == Decision::block;
  const auto rcode = blocked ? kRcodeREFUSED : 0;
  const auto flags = static_cast<std::uint16_t>(kFlagQR | kFlagRA | rcode);
  write_u16(out, query.id);
  write_u16(out, flags);
  write_u16(out, 1); // qdcount

  auto encoded_answers = std::vector<std::vector<std::uint8_t>>();
  if (!blocked) {
    for (const auto& record : response.answer.records) {
      auto rdata = encode_rdata(query, record);
      if (rdata.empty()) continue;
      encoded_answers.push_back(std::move(rdata));
    }
  }
  write_u16(out, static_cast<std::uint16_t>(encoded_answers.size()));
  write_u16(out, 0);
  write_u16(out, 0);

  auto name = encode_name(query.qname);
  if (name.empty()) return {};
  out.insert(out.end(), name.begin(), name.end());
  write_u16(out, query.qtype);
  write_u16(out, query.qclass);

  for (const auto& rdata : encoded_answers) {
    out.push_back(0xC0);
    out.push_back(0x0C); // pointer to question name at offset 12
    write_u16(out, query.qtype);
    write_u16(out, query.qclass); // answer CLASS must echo the question's
    write_u32(out, static_cast<std::uint32_t>(response.answer.ttl.count()));
    write_u16(out, static_cast<std::uint16_t>(rdata.size()));
    out.insert(out.end(), rdata.begin(), rdata.end());
  }
  return out;
}

} // namespace sentineldns