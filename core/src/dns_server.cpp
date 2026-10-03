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
  bool is_hit = false;
  if (auto hit = cache_.get(q.question)) {
    answer = *hit;
    is_hit = true;
    telemetry_.record_cache_hit();
  } else {
    telemetry_.record_cache_miss();
    answer = resolver_.resolve(q);
    if (answer.records.empty()) {
      telemetry_.record_resolver_error();
    } else {
      cache_.put(q.question, answer);
    }
  }
  DnsResponse response{.decision = decision, .reason = {}, .answer = std::move(answer)};
  telemetry_.record(QueryEvent{q, response, is_hit});
  return response;
}
}
