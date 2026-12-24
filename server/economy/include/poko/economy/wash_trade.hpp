// EXC-06 (spec 09): wash-trade detection. A pair that alternates the same
// share between itself at a near-identical price, or a self-trade, is flagged
// once, opens a Poko Mod case through ECO-06's monitor, and carries a balanced
// reversal of every flagged trade so an overturn restores pre-trade balances.
#pragma once

#include "poko/economy/fraud.hpp"
#include "poko/economy/reversal.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace poko::economy {

inline constexpr std::uint32_t kWashTradeMinTrades = 4;
inline constexpr std::uint64_t kWashTradeWindowMs = 24ull * 60 * 60 * 1000;
// Price tolerance: 1% of the window's mean price (circuit-breaker scale).
inline constexpr std::int64_t kWashTradePriceToleranceMilli = 10; // 1.0%

struct Trade {
  std::string tx_id; // settled pokoin transaction id
  std::string game_id;
  std::string session_id;
  std::string buyer;
  std::string seller;
  std::string share_id;
  std::int64_t price_milli = 0; // Pokoins x 1000 per share
  std::int64_t quantity = 0;
  std::uint64_t at = 0;
  std::vector<LedgerRow> pokoin_rows; // the trade's settled pokoin effects
};

struct WashFinding {
  bool flagged = false;
  bool self_trade = false;
  std::string game_id;
  std::string session_id;
  std::string share_id;
  std::string case_id; // opened fraud case, empty when below threshold
  std::vector<std::string> suspect_ids;
  std::vector<std::string> evidence_tx_ids;
  std::vector<ReversalEntry> reversal_entries;

  [[nodiscard]] Transaction reversal(std::string_view id, std::uint64_t at) const {
    return make_reversal(id, reversal_entries, at);
  }
};

class WashTradeGuard {
 public:
  explicit WashTradeGuard(FraudMonitor& monitor) : monitor_(monitor) {}

  // Observes one settled trade. Flags a self-trade at once; flags a pair
  // after four alternating near-equal-price trades inside 24 hours. Each
  // (pair, share) opens at most one case.
  WashFinding observe(Trade const& trade, std::uint64_t now) {
    WashFinding finding;
    finding.game_id = trade.game_id;
    finding.session_id = trade.session_id;
    finding.share_id = trade.share_id;
    finding.self_trade = trade.buyer == trade.seller;
    finding.suspect_ids = finding.self_trade
                              ? std::vector<std::string>{trade.buyer}
                              : std::vector<std::string>{trade.buyer, trade.seller};

    if (trade.buyer.empty() || trade.seller.empty()) return finding;

    Group& group = groups_[group_key(trade)];
    group.trades.push_back(trade);

    std::vector<Trade> window;
    std::vector<Trade> const* flagged = nullptr;
    if (finding.self_trade) {
      flagged = &group.trades; // the single self-trade
    } else if (!group.flagged) {
      window = wash_window(group.trades);
      if (!window.empty()) flagged = &window;
    }
    if (flagged == nullptr || group.flagged) return finding;
    group.flagged = true;

    finding.flagged = true;
    std::int64_t amount = 0;
    for (Trade const& t : *flagged) {
      amount += t.price_milli * t.quantity / 1000;
      finding.evidence_tx_ids.push_back(t.tx_id);
      for (LedgerRow const& row : t.pokoin_rows) {
        finding.reversal_entries.push_back({row.account, -row.delta});
      }
    }

    FraudObservation observation;
    observation.signal =
        finding.self_trade ? FraudSignal::self_trade : FraudSignal::wash_trade;
    observation.game_id = trade.game_id;
    observation.session_id = trade.session_id;
    observation.suspect_ids = finding.suspect_ids;
    observation.evidence_cids = finding.evidence_tx_ids;
    observation.occurrences = static_cast<unsigned>(flagged->size());
    observation.amount = amount;
    FraudCase const opened = monitor_.report(observation, now);
    if (opened.opened) finding.case_id = opened.case_id;
    return finding;
  }

 private:
  struct Group {
    std::vector<Trade> trades;
    bool flagged = false;
  };

  static std::string group_key(Trade const& trade) {
    const std::string& a = trade.buyer < trade.seller ? trade.buyer : trade.seller;
    const std::string& b = trade.buyer < trade.seller ? trade.seller : trade.buyer;
    return a + '|' + b + '|' + trade.share_id;
  }

  // Returns the alternating, near-equal-price trades inside the 24 h window.
  static std::vector<Trade> wash_window(std::vector<Trade> const& trades) {
    std::vector<Trade> window;
    for (auto it = trades.rbegin(); it != trades.rend(); ++it) {
      if (window.empty()) {
        window.push_back(*it);
        continue;
      }
      if (it->at + kWashTradeWindowMs < window.back().at) break;
      // Alternation: the next older trade has the opposite buyer.
      if (it->buyer == window.back().buyer) break;
      window.push_back(*it);
    }
    if (window.size() < kWashTradeMinTrades) return {};

    std::int64_t min_price = window.front().price_milli;
    std::int64_t max_price = window.front().price_milli;
    for (Trade const& t : window) {
      min_price = std::min(min_price, t.price_milli);
      max_price = std::max(max_price, t.price_milli);
    }
    if (max_price == 0) return {};
    const std::int64_t spread_milli = (max_price - min_price) * 1000 / max_price;
    if (spread_milli > kWashTradePriceToleranceMilli) return {};
    return window;
  }

  FraudMonitor& monitor_;
  std::unordered_map<std::string, Group> groups_;
};

}  // namespace poko::economy
