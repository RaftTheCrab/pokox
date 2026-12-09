// EXC-08: per-trader trust score over settled exchange activity (plan 02,
// "ADD trust score | EXC-08, MOD-10"). The score is review input only: it
// orders the moderation review queue and never grants or removes a trading
// privilege, so a low score cannot become a silent punishment.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy {

inline constexpr int kTradeTrustMin = 0;
inline constexpr int kTradeTrustMax = 100;
inline constexpr int kTradeTrustStart = 50;

// A trader carrying an EXC-06 wash finding never scores above the watch band,
// however much clean volume follows it.
inline constexpr int kTradeTrustWashCeiling = 39;

// Privileges come from the spec 09 exchange rules (lock-up, position cap,
// listing requirements), never from this score. The constant exists so a test
// can assert the policy instead of inferring it from a missing call.
inline constexpr bool kTradeTrustGrantsPrivileges = false;

struct TraderRecord {
  std::int64_t settled_trades = 0;
  std::int64_t distinct_counterparties = 0;
  std::int64_t days_active = 0;
  std::int64_t wash_flags = 0;           // EXC-06 findings
  std::int64_t reversed_trades = 0;      // overturned on appeal
  std::int64_t position_cap_breaches = 0;
  std::int64_t lockup_violations = 0;
  bool moderation_suspended = false;     // a MOD action is in force
};

enum class TradeTrustBand : std::uint8_t {
  suspended,
  untrusted,
  watch,
  standard,
  established,
};

[[nodiscard]] inline std::string_view name(TradeTrustBand band) {
  switch (band) {
    case TradeTrustBand::suspended: return "suspended";
    case TradeTrustBand::untrusted: return "untrusted";
    case TradeTrustBand::watch: return "watch";
    case TradeTrustBand::standard: return "standard";
    case TradeTrustBand::established: return "established";
  }
  return "unknown";
}

namespace detail {
[[nodiscard]] inline std::int64_t non_negative(std::int64_t value) {
  return value < 0 ? 0 : value;
}
}  // namespace detail

// Deterministic integer scoring: the same record always yields the same score,
// so a review queue built from it is reproducible from stored counters.
[[nodiscard]] inline int trade_trust_score(const TraderRecord& record) {
  if (record.moderation_suspended) return kTradeTrustMin;

  std::int64_t score = kTradeTrustStart;
  score += std::min<std::int64_t>(
      20, detail::non_negative(record.settled_trades) / 5);
  score += std::min<std::int64_t>(
      15, detail::non_negative(record.distinct_counterparties));
  score += std::min<std::int64_t>(
      15, detail::non_negative(record.days_active) / 7);
  score -= 25 * detail::non_negative(record.wash_flags);
  score -= 10 * detail::non_negative(record.reversed_trades);
  score -= 10 * detail::non_negative(record.position_cap_breaches);
  score -= 15 * detail::non_negative(record.lockup_violations);
  if (record.wash_flags > 0) {
    score = std::min<std::int64_t>(score, kTradeTrustWashCeiling);
  }
  score = std::clamp<std::int64_t>(score, kTradeTrustMin, kTradeTrustMax);
  return static_cast<int>(score);
}

[[nodiscard]] inline TradeTrustBand trade_trust_band(const TraderRecord& record) {
  if (record.moderation_suspended) return TradeTrustBand::suspended;
  const int score = trade_trust_score(record);
  if (score < 20) return TradeTrustBand::untrusted;
  if (score < 40) return TradeTrustBand::watch;
  if (score < 75) return TradeTrustBand::standard;
  return TradeTrustBand::established;
}

// Higher comes first in the review queue.
[[nodiscard]] inline int review_priority(const TraderRecord& record) {
  return kTradeTrustMax - trade_trust_score(record);
}

class TradeTrustBook {
 public:
  // Returns false for an empty trader id rather than inventing an account.
  bool set(std::string_view trader, const TraderRecord& record) {
    if (trader.empty()) return false;
    traders_[std::string(trader)] = record;
    return true;
  }

  [[nodiscard]] const TraderRecord* find(std::string_view trader) const {
    const auto it = traders_.find(std::string(trader));
    return it == traders_.end() ? nullptr : &it->second;
  }

  // An unknown trader is neutral, never worst: absence of history is not
  // evidence of abuse.
  [[nodiscard]] int score_of(std::string_view trader) const {
    const TraderRecord* record = find(trader);
    return record == nullptr ? kTradeTrustStart : trade_trust_score(*record);
  }

  // Worst score first; ties keep ascending trader id, so the queue is stable
  // across runs.
  [[nodiscard]] std::vector<std::string> review_queue() const {
    std::vector<std::string> queue;
    queue.reserve(traders_.size());
    for (const auto& entry : traders_) queue.push_back(entry.first);
    std::stable_sort(queue.begin(), queue.end(),
                     [this](const std::string& a, const std::string& b) {
                       return trade_trust_score(traders_.at(a)) <
                              trade_trust_score(traders_.at(b));
                     });
    return queue;
  }

  [[nodiscard]] std::size_t size() const { return traders_.size(); }

 private:
  std::map<std::string, TraderRecord> traders_;
};

}  // namespace poko::economy
