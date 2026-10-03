#pragma once
#include "sentineldns/types.hpp"
#include <string>
#include <vector>

namespace sentineldns {

struct ThreatRule {
  std::string pattern;
  std::string category;
  Decision decision = Decision::block;
  std::string reason;
};

class IThreatEngine {
 public:
  virtual ~IThreatEngine() = default;
  virtual ThreatAssessment assess(const QueryContext&) const = 0;
};

class ThreatEngine final : public IThreatEngine {
 public:
  explicit ThreatEngine(std::vector<ThreatRule> rules = {});

  ThreatAssessment assess(const QueryContext& query) const override;
  void add_rule(ThreatRule rule);
  const std::vector<ThreatRule>& rules() const { return rules_; }

 private:
  std::vector<ThreatRule> rules_;
};

} // namespace sentineldns
