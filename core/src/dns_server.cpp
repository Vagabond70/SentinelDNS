#include "sentineldns/dns_server.hpp"
#include <utility>
namespace sentineldns {
DnsServer::DnsServer(IPolicyEngine& p, ICache& c, IResolver& r, IThreatEngine& t, ITelemetry& m): policy_(p), cache_(c), resolver_(r), threat_(t), telemetry_(m) {}
DnsResponse DnsServer::handle(const QueryContext& q) {
  const auto policy = policy_.evaluate(q);
  if (policy.decision == Decision::block) {
    DnsResponse response{.decision = Decision::block, .reason = policy.reason, .answer = {}};
    telemetry_.record({q, response});
    return response;
  }

  const auto threat = threat_.assess(q);
  if (threat.decision == Decision::block) {
    DnsResponse response{.decision = Decision::block, .reason = threat.reason, .answer = {}};
    telemetry_.record({q, response});
    return response;
  }

  const Decision decision = policy.decision == Decision::observe || threat.decision == Decision::observe
      ? Decision::observe : Decision::allow;
  DnsAnswer answer;
  if (auto hit = cache_.get(q.question)) answer = *hit;
  else {
    answer = resolver_.resolve(q);
    cache_.put(q.question, answer);
  }
  DnsResponse response{.decision = decision, .reason = {}, .answer = std::move(answer)};
  telemetry_.record({q, response});
  return response;
}
} // TODO: listener, wire parsing, TTLs
