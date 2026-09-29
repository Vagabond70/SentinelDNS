#include "sentineldns/dns_wire.hpp"
#include "sentineldns/types.hpp"
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

namespace {
using namespace sentineldns;

std::vector<std::uint8_t> bytes(const std::vector<std::uint8_t>& data) { return data; }
std::uint16_t u16(const std::vector<std::uint8_t>& p, std::size_t o) { return static_cast<std::uint16_t>((p[o] << 8) | p[o + 1]); }
std::uint32_t u32(const std::vector<std::uint8_t>& p, std::size_t o) {
  return (static_cast<std::uint32_t>(p[o]) << 24) | (static_cast<std::uint32_t>(p[o + 1]) << 16) |
         (static_cast<std::uint32_t>(p[o + 2]) << 8) | static_cast<std::uint32_t>(p[o + 3]);
}

void encode_query_round_trips() {
  const DnsQuery q{0xBEEF, 28, 1, "api.internal.example.test"};
  const auto wire = encode_query(q);
  assert(!wire.empty());
  const auto parsed = parse_query(wire);
  assert(parsed.ok);
  assert(parsed.query.id == 0xBEEF);
  assert(parsed.query.qtype == 28);
  assert(parsed.query.qclass == 1);
  assert(parsed.query.qname == "api.internal.example.test");
}

void parses_hand_built_query() {
  const std::vector<std::uint8_t> wire = bytes({
    0x12, 0x34, 0x01, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x07, 'e', 'x', 'a', 'm', 'p', 'l', 'e',
    0x03, 'c', 'o', 'm',
    0x00,
    0x00, 0x01, // QTYPE A
    0x00, 0x01  // QCLASS IN
  });
  const auto parsed = parse_query(wire);
  assert(parsed.ok);
  assert(parsed.query.id == 0x1234);
  assert(parsed.query.qname == "example.com");
  assert(parsed.query.qtype == 1);
  assert(parsed.query.qclass == 1);
}

void truncated_header_rejected() {
  const auto parsed = parse_query(bytes({0x12, 0x34, 0x01, 0x00}));
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::truncated);
}

void missing_question_rejected() {
  std::vector<std::uint8_t> wire(12, 0);
  wire[2] = 0x00; // QR clear, opcode 0
  wire[4] = 0x00;
  wire[5] = 0x00; // qdcount 0
  const auto parsed = parse_query(wire);
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::missing_question);
}

void response_packet_rejected_as_query() {
  std::vector<std::uint8_t> wire = bytes({
    0xAA, 0xAA, 0x81, 0x80, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x07, 'e', 'x', 'a', 'm', 'p', 'l', 'e', 0x03, 'c', 'o', 'm', 0x00, 0x00, 0x01, 0x00, 0x01
  });
  const auto parsed = parse_query(wire);
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::not_a_query);
}

void unsupported_opcode_rejected() {
  std::vector<std::uint8_t> wire(12, 0);
  wire[2] = 0x10; // opcode 2 in bits 11-14 (0x10 << 11)
  wire[3] = 0x00;
  wire[4] = 0x00;
  wire[5] = 0x01;
  const auto parsed = parse_query(wire);
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::unsupported_opcode);
}

void oversized_label_rejected() {
  std::vector<std::uint8_t> wire(12, 0);
  wire[4] = 0x00;
  wire[5] = 0x01; // qdcount 1
  wire.push_back(0x40); // label length 64 > 63
  wire.push_back(0x00);
  const auto parsed = parse_query(wire);
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::malformed_name);
}

void looping_pointer_rejected() {
  std::vector<std::uint8_t> wire(12, 0);
  wire[4] = 0x00;
  wire[5] = 0x01; // qdcount 1
  wire.push_back(0xC0);
  wire.push_back(0x0C); // pointer to its own offset 12
  const auto parsed = parse_query(wire);
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::malformed_name);
}

void allow_response_encodes_a_answers() {
  const DnsQuery q{0x2222, 1, 1, "example.com"};
  const DnsResponse r{Decision::allow, {}, DnsAnswer{{"203.0.113.7"}, std::chrono::seconds{300}}};
  const auto wire = encode_response(q, r);
  const std::size_t answer_offset = 18 + q.qname.size(); // 12 header + (len+2) name + 4 type/class
  assert(wire.size() == 45);
  assert(u16(wire, 0) == 0x2222);
  assert((u16(wire, 2) & 0x8000) != 0); // QR
  assert((u16(wire, 2) & 0x000F) == 0); // rcode 0
  assert(u16(wire, 4) == 1);            // qdcount
  assert(u16(wire, 6) == 1);            // ancount
  assert(wire[answer_offset] == 0xC0 && wire[answer_offset + 1] == 0x0C); // name points at offset 12
  assert(u16(wire, answer_offset + 2) == 1 && u16(wire, answer_offset + 4) == 1); // A IN
  assert(u32(wire, answer_offset + 6) == 300);
  assert(u16(wire, answer_offset + 10) == 4);
  assert(wire[answer_offset + 12] == 203 && wire[answer_offset + 13] == 0 &&
         wire[answer_offset + 14] == 113 && wire[answer_offset + 15] == 7);
}

void allow_response_encodes_aaaa_answers() {
  const DnsQuery q{0x3333, 28, 1, "example.test"};
  const DnsResponse r{Decision::allow, {}, DnsAnswer{{"2001:db8::1"}, std::chrono::seconds{60}}};
  const auto wire = encode_response(q, r);
  const std::size_t answer_offset = 18 + q.qname.size();
  assert(u16(wire, 0) == 0x3333);
  assert(u16(wire, 6) == 1);
  assert(u16(wire, answer_offset + 2) == 28);
  assert(u16(wire, answer_offset + 10) == 16); // rdlength
  // 2001:0db8:0000:0000:0000:0000:0000:0001
  assert(wire[answer_offset + 12] == 0x20 && wire[answer_offset + 13] == 0x01);
  assert(wire[answer_offset + 14] == 0x0D && wire[answer_offset + 15] == 0xB8);
  assert(wire[answer_offset + 26] == 0x00 && wire[answer_offset + 27] == 0x01);
}

void invalid_ipv4_record_is_skipped() {
  const DnsQuery q{0x4444, 1, 1, "bad.test"};
  const DnsResponse r{Decision::allow, {}, DnsAnswer{{"not-an-ip"}, std::chrono::seconds{60}}};
  const auto wire = encode_response(q, r);
  assert(u16(wire, 6) == 0); // ancount, record skipped
  assert(u16(wire, 2) == 0x8080); // QR | RA, rcode 0
}

void block_returns_refused_without_answers() {
  const DnsQuery q{0x5555, 1, 1, "evil.test"};
  const DnsResponse r{Decision::block, "policy denied", DnsAnswer{}};
  const auto wire = encode_response(q, r);
  assert(u16(wire, 0) == 0x5555);
  assert(u16(wire, 2) == 0x8085); // QR | RA | REFUSED
  assert(u16(wire, 4) == 1);
  assert(u16(wire, 6) == 0); // no answers ever for a block
}

void raw_bytes_shape_used_for_unknown_qtypes() {
  const DnsQuery q{0x6666, 16, 1, "txt.test"};
  const DnsResponse r{Decision::allow, {}, DnsAnswer{{"hello"}, std::chrono::seconds{10}}};
  const auto wire = encode_response(q, r);
  const std::size_t answer_offset = 18 + q.qname.size();
  assert(u16(wire, 6) == 1);
  assert(u16(wire, answer_offset + 2) == 16); // TXT
  assert(u16(wire, answer_offset + 10) == 5); // rdlength "hello"
  assert(wire[answer_offset + 12] == 'h' && wire[answer_offset + 16] == 'o');
}

void empty_qname_rejected_on_encode() {
  const DnsQuery q{0x7777, 1, 1, ""};
  assert(encode_query(q).empty());
  const DnsResponse r{Decision::allow, {}, DnsAnswer{}};
  assert(encode_response(q, r).empty());
}

std::vector<std::uint8_t> query_with_question(const std::vector<std::uint8_t>& question) {
  std::vector<std::uint8_t> wire = bytes({0x12, 0x34, 0x01, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00});
  wire.insert(wire.end(), question.begin(), question.end());
  wire.insert(wire.end(), {0x00, 0x01, 0x00, 0x01});
  return wire;
}

void multiple_questions_rejected() {
  std::vector<std::uint8_t> wire(12, 0);
  wire[2] = 0x01;
  wire[4] = 0x00;
  wire[5] = 0x02; // qdcount 2
  wire.insert(wire.end(), {1, 'a', 0x00, 0x00, 0x01, 0x00, 0x01});
  wire.insert(wire.end(), {1, 'b', 0x00, 0x00, 0x01, 0x00, 0x01});
  const auto parsed = parse_query(wire);
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::unsupported_question_count);
}

void forward_pointer_rejected() {
  // A pointer at offset 12 to offset 16 points forward, which RFC 1035 forbids.
  const auto parsed = parse_query(query_with_question({0xC0, 0x10, 1, 'z', 0x00}));
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::malformed_name);
}

void pointer_into_header_rejected() {
  // Offset 0 is the transaction ID, never a name.
  const auto parsed = parse_query(query_with_question({0xC0, 0x00}));
  assert(!parsed.ok);
  assert(parsed.error == DnsWireError::malformed_name);
}

void compression_pointers_are_unusable_in_a_query() {
  // The question name begins at offset 12, so a backward pointer can only
  // reach the fixed header, which is never a name. Self-referential and
  // cyclic pointers must be rejected rather than decoded.
  for (const std::vector<std::uint8_t>& question :
       {std::vector<std::uint8_t>{0xC0, 0x0E},             // forward, to itself + 2
        std::vector<std::uint8_t>{0xC0, 0x0C},             // exact self reference
        std::vector<std::uint8_t>{1, 'a', 0xC0, 0x0C}}) {  // cyclic via own label
    const auto parsed = parse_query(query_with_question(question));
    assert(!parsed.ok);
    assert(parsed.error == DnsWireError::malformed_name);
  }
}

void leading_zero_ipv4_records_are_skipped() {
  const DnsQuery q{0x8888, 1, 1, "octal.test"};
  for (const char* record : {"01.2.3.4", "1.2.3.04", "1.2.3.00", "00.1.1.1"}) {
    const DnsResponse r{Decision::allow, {}, DnsAnswer{{record}, std::chrono::seconds{60}}};
    assert(u16(encode_response(q, r), 6) == 0);
  }
  const DnsResponse ok{Decision::allow, {}, DnsAnswer{{"0.0.0.0"}, std::chrono::seconds{60}}};
  assert(u16(encode_response(q, ok), 6) == 1);
}

void answer_class_echoes_question_class() {
  const DnsQuery q{0x9999, 1, 3, "version.bind"}; // CHAOS class
  const DnsResponse r{Decision::allow, {}, DnsAnswer{{"1.2.3.4"}, std::chrono::seconds{60}}};
  const auto wire = encode_response(q, r);
  const std::size_t answer_offset = 18 + q.qname.size();
  assert(u16(wire, 4) == 1);
  assert(u16(wire, 6) == 1);
  assert(u16(wire, answer_offset + 2) == 1);
  assert(u16(wire, answer_offset + 4) == 3); // CHAOS, matching the question
}

void block_suppresses_answers_for_any_class() {
  const DnsQuery q{0xAAAA, 1, 3, "evil.test"};
  const DnsResponse r{Decision::block, "policy denied", DnsAnswer{{"1.2.3.4"}, std::chrono::seconds{60}}};
  const auto wire = encode_response(q, r);
  assert(u16(wire, 2) == 0x8085);
  assert(u16(wire, 6) == 0);
}
}

int main() {
  encode_query_round_trips();
  parses_hand_built_query();
  truncated_header_rejected();
  missing_question_rejected();
  response_packet_rejected_as_query();
  unsupported_opcode_rejected();
  oversized_label_rejected();
  looping_pointer_rejected();
  allow_response_encodes_a_answers();
  allow_response_encodes_aaaa_answers();
  invalid_ipv4_record_is_skipped();
  block_returns_refused_without_answers();
  raw_bytes_shape_used_for_unknown_qtypes();
  empty_qname_rejected_on_encode();
  multiple_questions_rejected();
  forward_pointer_rejected();
  pointer_into_header_rejected();
  compression_pointers_are_unusable_in_a_query();
  leading_zero_ipv4_records_are_skipped();
  answer_class_echoes_question_class();
  block_suppresses_answers_for_any_class();
}