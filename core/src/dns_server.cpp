#include "sentineldns/dns_server.hpp"
namespace sentineldns {
DnsServer::DnsServer(IPolicyEngine& p, ICache& c, IResolver& r, IThreatEngine& t, ITelemetry& m): policy_(p), cache_(c), resolver_(r), threat_(t), telemetry_(m) {}
DnsResponse DnsServer::handle(const QueryContext& q) { if (auto policy = policy_.evaluate(q)) { telemetry_.record({q,*policy}); return *policy; } if (auto hit = cache_.get(q.question)) { telemetry_.record({q,*hit}); return *hit; } auto response = resolver_.resolve(q); auto assessment = threat_.assess(q); if (assessment.decision == Decision::block) response = {.decision=Decision::block,.reason=assessment.reason,.answers={}}; cache_.put(q.question,response); telemetry_.record({q,response}); return response; }
} // TODO: listener, wire parsing, TTLs
