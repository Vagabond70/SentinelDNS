#include "sentineldns/cache.hpp"
#include <string>
#include <utility>
namespace sentineldns {

namespace {
std::size_t hashCombine(std::size_t a, std::size_t b) { return a ^ (b + 0x9e3779b97f4a7c15ULL + (a << 6) + (a >> 2)); }
}

std::size_t MemoryCache::QuestionHash::operator()(const DnsQuestion& q) const {
  return hashCombine(std::hash<std::string>{}(q.domain), std::hash<std::string>{}(q.record_type));
}
bool MemoryCache::QuestionEqual::operator()(const DnsQuestion& a, const DnsQuestion& b) const {
  return a.domain == b.domain && a.record_type == b.record_type;
}

MemoryCache::MemoryCache(std::size_t max_entries) : MemoryCache(max_entries, [] { return Clock::now(); }) {}
MemoryCache::MemoryCache(std::size_t max_entries, std::function<Clock::time_point()> now) : max_entries_(max_entries), now_(std::move(now)) {}

std::optional<DnsAnswer> MemoryCache::get(const DnsQuestion& question) {
  const auto it = map_.find(question);
  if (it == map_.end()) return std::nullopt;
  if (it->second.expires_at <= now_()) {
    order_.erase(it->second.order_iter);
    map_.erase(it);
    return std::nullopt;
  }
  return it->second.answer;
}

void MemoryCache::put(const DnsQuestion& question, const DnsAnswer& answer) {
  const auto now = now_();
  if (answer.ttl.count() <= 0 || max_entries_ == 0) return;
  const auto expires_at = now + answer.ttl;

  const auto existing = map_.find(question);
  if (existing != map_.end()) {
    order_.erase(existing->second.order_iter);
    order_.push_back(question);
    existing->second = Entry{answer, expires_at, std::prev(order_.end())};
    return;
  }

  // Reclaim only when actually at capacity. The expired scan is O(n), and
  // expiry is otherwise handled lazily on access, so skipping it below
  // capacity is behaviour-free and keeps steady-state inserts O(1).
  if (map_.size() >= max_entries_) {
    evictExpired(now);
    if (map_.size() >= max_entries_) evictOldest();
  }

  order_.push_back(question);
  map_.emplace(question, Entry{answer, expires_at, std::prev(order_.end())});
}

void MemoryCache::flush() {
  map_.clear();
  order_.clear();
}

void MemoryCache::evictExpired(Clock::time_point now) {
  for (auto it = map_.begin(); it != map_.end();) {
    if (it->second.expires_at <= now) {
      order_.erase(it->second.order_iter);
      it = map_.erase(it);
    } else {
      ++it;
    }
  }
}

void MemoryCache::evictOldest() {
  if (order_.empty()) return;
  map_.erase(order_.front());
  order_.pop_front();
}
} // namespace sentineldns