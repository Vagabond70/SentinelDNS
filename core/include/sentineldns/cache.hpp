#pragma once
#include "sentineldns/types.hpp"
#include <chrono>
#include <cstddef>
#include <functional>
#include <list>
#include <optional>
#include <unordered_map>
namespace sentineldns {
// Stores only upstream DNS answers. Implementations enforce the answer TTL and
// must never store policy or threat decisions. A future decision cache is a
// separate abstraction.
class ICache { public: virtual ~ICache() = default; virtual std::optional<DnsAnswer> get(const DnsQuestion&) = 0; virtual void put(const DnsQuestion&, const DnsAnswer&) = 0; virtual void flush() = 0; };

// In-memory ICache alongside the existing interface. Answers live for their
// TTL; TTL <= 0 answers are never stored. At max_entries, expired entries are
// evicted first and then the oldest inserted entry (FIFO). Expired entries are
// purged lazily on access. Not thread-safe; callers synchronize.
class MemoryCache final : public ICache {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::size_t kDefaultMaxEntries = 10000;
  explicit MemoryCache(std::size_t max_entries = kDefaultMaxEntries);
  MemoryCache(std::size_t max_entries, std::function<Clock::time_point()> now);
  std::optional<DnsAnswer> get(const DnsQuestion&) override;
  void put(const DnsQuestion&, const DnsAnswer&) override;
  void flush() override;
  std::size_t size() const { return map_.size(); }
 private:
  struct QuestionHash { std::size_t operator()(const DnsQuestion&) const; };
  struct QuestionEqual { bool operator()(const DnsQuestion&, const DnsQuestion&) const; };
  struct Entry { DnsAnswer answer; Clock::time_point expires_at; std::list<DnsQuestion>::iterator order_iter; };
  void evictExpired(Clock::time_point now);
  void evictOldest();
  std::size_t max_entries_;
  std::function<Clock::time_point()> now_;
  std::unordered_map<DnsQuestion, Entry, QuestionHash, QuestionEqual> map_;
  std::list<DnsQuestion> order_;
};
} // namespace sentineldns