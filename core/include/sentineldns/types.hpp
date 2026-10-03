#pragma once
#include <chrono>
#include <string>
#include <vector>

namespace sentineldns {
enum class Decision { allow, block, observe };
struct DnsQuestion { std::string domain; std::string record_type = "A"; };
// A DNS answer is protocol data. It deliberately contains no security decision.
struct DnsAnswer { std::vector<std::string> records; std::chrono::seconds ttl{0}; };
struct DnsResponse { Decision decision = Decision::allow; std::string reason; DnsAnswer answer; };
struct QueryContext { DnsQuestion question; std::string client_id; std::chrono::system_clock::time_point received_at{}; };
struct Policy { std::string id; std::string pattern; Decision decision = Decision::block; bool enabled = true; std::string reason; };
struct PolicyAssessment { Decision decision = Decision::allow; std::string reason; };
struct ThreatAssessment { Decision decision = Decision::allow; std::string category; std::string reason; };
} // namespace sentineldns
