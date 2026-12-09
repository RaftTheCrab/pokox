// STU-11: developer revenue dashboard (plan 02, "ADD revenue dashboard").
// A read-only Studio projection over settled ledger revenue. Rows arrive from
// the authority ledger keyed by transaction id; the dashboard aggregates them
// per game and per week and applies the spec 04 85/15 developer/platform
// split. It never posts, reverses or edits a ledger row.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::studio {

// Spec 04: "85/15 revenue share through the ledger". Basis points so the
// split is exact integer math.
inline constexpr std::int64_t kDeveloperShareBps = 8500;
inline constexpr std::int64_t kPlatformShareBps = 1500;
inline constexpr std::int64_t kBpsDenominator = 10'000;
static_assert(kDeveloperShareBps + kPlatformShareBps == kBpsDenominator,
              "revenue split must cover the whole gross");

// The dashboard is a projection. Nothing in this header can write to a ledger.
inline constexpr bool kRevenueDashboardWritesLedger = false;

inline constexpr std::uint64_t kSecondsPerWeek = 7ull * 24ull * 60ull * 60ull;
inline constexpr std::size_t kTrailingWeeks = 4;

enum class RevenueSource : std::uint8_t {
  asset_sale,     // store/marketplace asset purchase
  mute_library,   // Mute package purchase (spec 04)
  supporter_key,  // in-platform supporter key
  other,
};

[[nodiscard]] inline std::string_view name(RevenueSource source) {
  switch (source) {
    case RevenueSource::asset_sale: return "asset_sale";
    case RevenueSource::mute_library: return "mute_library";
    case RevenueSource::supporter_key: return "supporter_key";
    case RevenueSource::other: return "other";
  }
  return "unknown";
}

struct RevenueSplit {
  std::int64_t gross = 0;
  std::int64_t developer = 0;  // floor(gross * 85 / 100)
  std::int64_t platform = 0;   // gross - developer (absorbs the remainder)
};

// Floor on the developer side so the platform pool absorbs the rounding
// remainder, matching EXC-05 dividend floor math. developer + platform == gross.
[[nodiscard]] inline RevenueSplit split_revenue(std::int64_t gross) {
  RevenueSplit split;
  if (gross <= 0) return split;
  split.gross = gross;
  split.developer = (gross * kDeveloperShareBps) / kBpsDenominator;
  split.platform = gross - split.developer;
  return split;
}

[[nodiscard]] inline std::uint64_t week_start_of(std::uint64_t at) {
  return at - (at % kSecondsPerWeek);
}

struct RevenueEvent {
  std::string tx_id;       // ledger transaction id, the dedupe key
  std::string game_id;
  std::uint64_t settled_at = 0;
  std::int64_t gross = 0;  // whole Pokoins, > 0
  RevenueSource source = RevenueSource::other;
};

enum class RevenueError : std::uint8_t {
  none,
  empty_tx_id,
  empty_game,
  non_positive_gross,
  duplicate_tx,
};

[[nodiscard]] inline std::string_view name(RevenueError error) {
  switch (error) {
    case RevenueError::none: return "none";
    case RevenueError::empty_tx_id: return "empty_tx_id";
    case RevenueError::empty_game: return "empty_game";
    case RevenueError::non_positive_gross: return "non_positive_gross";
    case RevenueError::duplicate_tx: return "duplicate_tx";
  }
  return "unknown";
}

struct WeekRow {
  std::uint64_t week_start = 0;
  std::int64_t gross = 0;
  std::int64_t developer = 0;
  std::int64_t platform = 0;
  std::uint32_t transactions = 0;
};

struct GameSummary {
  std::string game_id;
  std::int64_t lifetime_gross = 0;
  std::int64_t lifetime_developer = 0;
  std::int64_t lifetime_platform = 0;
  std::uint32_t transactions = 0;
  std::optional<WeekRow> best_week;
  // Mean developer take over the last kTrailingWeeks calendar weeks ending at
  // the week containing `as_of`. Weeks with no revenue count as zero.
  std::int64_t trailing_developer_avg = 0;
};

class RevenueDashboard {
 public:
  RevenueError record(RevenueEvent event) {
    if (event.tx_id.empty()) return RevenueError::empty_tx_id;
    if (event.game_id.empty()) return RevenueError::empty_game;
    if (event.gross <= 0) return RevenueError::non_positive_gross;
    if (!seen_.insert(event.tx_id).second) return RevenueError::duplicate_tx;

    const RevenueSplit split = split_revenue(event.gross);
    WeekRow& row = weeks_[event.game_id][week_start_of(event.settled_at)];
    row.week_start = week_start_of(event.settled_at);
    row.gross += split.gross;
    row.developer += split.developer;
    row.platform += split.platform;
    row.transactions += 1;
    by_source_[event.game_id][event.source] += split.gross;
    return RevenueError::none;
  }

  [[nodiscard]] std::size_t transactions() const { return seen_.size(); }

  [[nodiscard]] std::vector<std::string> games() const {
    std::vector<std::string> ids;
    ids.reserve(weeks_.size());
    for (const auto& entry : weeks_) ids.push_back(entry.first);
    return ids;  // std::map keeps them sorted
  }

  // Oldest week first.
  [[nodiscard]] std::vector<WeekRow> weekly(std::string_view game_id) const {
    std::vector<WeekRow> rows;
    const auto it = weeks_.find(std::string(game_id));
    if (it == weeks_.end()) return rows;
    rows.reserve(it->second.size());
    for (const auto& entry : it->second) rows.push_back(entry.second);
    return rows;
  }

  [[nodiscard]] std::int64_t gross_by_source(std::string_view game_id,
                                             RevenueSource source) const {
    const auto game = by_source_.find(std::string(game_id));
    if (game == by_source_.end()) return 0;
    const auto it = game->second.find(source);
    return it == game->second.end() ? 0 : it->second;
  }

  [[nodiscard]] GameSummary summary(std::string_view game_id,
                                    std::uint64_t as_of) const {
    GameSummary out;
    out.game_id.assign(game_id);
    const auto it = weeks_.find(out.game_id);
    if (it == weeks_.end()) return out;

    for (const auto& entry : it->second) {
      const WeekRow& row = entry.second;
      out.lifetime_gross += row.gross;
      out.lifetime_developer += row.developer;
      out.lifetime_platform += row.platform;
      out.transactions += row.transactions;
      if (!out.best_week || row.gross > out.best_week->gross) out.best_week = row;
    }

    const std::uint64_t current_week = week_start_of(as_of);
    std::int64_t trailing = 0;
    for (std::size_t i = 0; i < kTrailingWeeks; ++i) {
      const std::uint64_t back = static_cast<std::uint64_t>(i) * kSecondsPerWeek;
      if (back > current_week) break;
      const auto week = it->second.find(current_week - back);
      if (week != it->second.end()) trailing += week->second.developer;
    }
    out.trailing_developer_avg = trailing / static_cast<std::int64_t>(kTrailingWeeks);
    return out;
  }

  // Deterministic CSV for the Studio export button. One row per week.
  [[nodiscard]] std::string csv(std::string_view game_id) const {
    std::string out = "week_start,gross,developer,platform,transactions\n";
    for (const WeekRow& row : weekly(game_id)) {
      out += std::to_string(row.week_start);
      out += ',';
      out += std::to_string(row.gross);
      out += ',';
      out += std::to_string(row.developer);
      out += ',';
      out += std::to_string(row.platform);
      out += ',';
      out += std::to_string(row.transactions);
      out += '\n';
    }
    return out;
  }

  // Cross-check: every stored week row must still satisfy the split identity.
  [[nodiscard]] bool conserved() const {
    for (const auto& game : weeks_) {
      for (const auto& entry : game.second) {
        const WeekRow& row = entry.second;
        if (row.developer + row.platform != row.gross) return false;
        if (row.gross < 0 || row.developer < 0 || row.platform < 0) return false;
      }
    }
    return true;
  }

 private:
  std::set<std::string> seen_;
  std::map<std::string, std::map<std::uint64_t, WeekRow>> weeks_;
  std::map<std::string, std::map<RevenueSource, std::int64_t>> by_source_;
};

}  // namespace poko::studio
