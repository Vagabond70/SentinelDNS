#include "sentineldns/threat_engine.hpp"
#include <cctype>
#include <string_view>
#include <utility>

namespace sentineldns {

namespace {

char lower(char c) { return static_cast<char>(std::tolower(static_cast<unsigned char>(c))); }

std::string strip_trailing_dots(std::string_view pattern) {
  std::size_t end = pattern.size();
  while (end > 0 && pattern[end - 1] == '.') --end;
  return std::string(pattern.substr(0, end));
}

bool equals_ignore_case(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (std::size_t i = 0; i < a.size(); ++i) {
    if (lower(a[i]) != lower(b[i])) return false;
  }
  return true;
}

bool matches(const std::string& pattern, std::string_view domain) {
  if (pattern.empty() || domain.empty()) return false;
  if (equals_ignore_case(domain, pattern)) return true;
  if (domain.size() <= pattern.size()) return false;
  const auto dot = domain.size() - pattern.size() - 1;
  if (domain[dot] != '.') return false;
  return equals_ignore_case(domain.substr(dot + 1), pattern);
}

} // namespace

ThreatEngine::ThreatEngine(std::vector<ThreatRule> rules) : rules_(std::move(rules)) {
  for (auto& r : rules_) r.pattern = strip_trailing_dots(r.pattern);
}

void ThreatEngine::add_rule(ThreatRule rule) {
  rule.pattern = strip_trailing_dots(rule.pattern);
  rules_.push_back(std::move(rule));
}

ThreatAssessment ThreatEngine::assess(const QueryContext& query) const {
  const auto& domain = query.question.domain;
  const ThreatRule* best = nullptr;
  std::size_t best_len = 0;
  for (const auto& rule : rules_) {
    if (!matches(rule.pattern, domain)) continue;
    if (rule.pattern.size() > best_len) {
      best = &rule;
      best_len = rule.pattern.size();
    }
  }
  if (best == nullptr) return {};
  std::string reason = !best->reason.empty() ? best->reason : ("threat " + best->category);
  return ThreatAssessment{best->decision, best->category, std::move(reason)};
}

} // namespace sentineldns
