// P6 D3 (P5 gap 3): the fraud and wash-trade invariants get their own
// registered binary instead of riding the step-up harness. ECO-06: every
// signal opens a case and no signal bans; a repeated signal reuses the case.
// EXC-06: a self-trade flags at once, a wash pair flags on the fourth
// alternating near-equal trade inside the 24 h window, and every finding
// carries a reversal that sums to zero per currency.
#include "poko/economy/fraud.hpp"
#include "poko/economy/wash_trade.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {

void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "EXC-06 failed: " << message << '\n';
    std::exit(1);
  }
}

}  // namespace

int main() {
  using namespace poko::economy;
  using namespace poko::moderation;

  { // ECO-06: each signal crosses its threshold, opens one case, and dedups.
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    FraudMonitor monitor(cases);

    FraudObservation nothing;
    check(!monitor.report(nothing, 0).opened, "an empty observation opens nothing");

    FraudObservation wash;
    wash.signal = FraudSignal::wash_trade;
    wash.game_id = "g-1";
    wash.suspect_ids = {"player:a", "player:b"};
    wash.occurrences = 1;
    wash.amount = 500;
    check(!monitor.report(wash, 100).opened, "one wash observation is below threshold");
    wash.occurrences = 2;
    const FraudCase opened = monitor.report(wash, 200);
    check(opened.opened && cases.size() == 1, "a wash-trade signal opens a case");
    check(cases.find(opened.case_id) != nullptr && cases.find(opened.case_id)->status == CaseStatus::open,
          "the fraud case starts Open with no auto-ban");
    const FraudCase repeat = monitor.report(wash, 300);
    check(!repeat.opened && repeat.case_id == opened.case_id && cases.size() == 1,
          "a repeated signal reuses the case");

    FraudObservation young;
    young.signal = FraudSignal::young_max_payout;
    young.game_id = "g-1";
    young.suspect_ids = {"player:y"};
    young.young_accounts = true;
    young.amount = 4'999;
    check(!monitor.report(young, 400).opened, "a young account below the cap is quiet");
    young.amount = 5'000;
    check(monitor.report(young, 500).opened, "a young account at the cap opens a case");

    FraudObservation velocity;
    velocity.signal = FraudSignal::balance_velocity;
    velocity.game_id = "g-1";
    velocity.suspect_ids = {"player:v"};
    velocity.sigma = 4.9;
    check(!monitor.report(velocity, 600).opened, "4.9 sigma is below the velocity line");
    velocity.sigma = 5.0;
    check(monitor.report(velocity, 700).opened, "5 sigma opens a case");

    FraudObservation shared;
    shared.signal = FraudSignal::shared_device;
    shared.game_id = "g-1";
    shared.suspect_ids = {"player:s1", "player:s2"};
    shared.occurrences = 1;
    check(monitor.report(shared, 800).opened, "a shared device opens a case");

    FraudObservation same_input;
    same_input.signal = FraudSignal::identical_input_hash;
    same_input.game_id = "g-1";
    same_input.suspect_ids = {"player:i1", "player:i2"};
    check(!monitor.report(same_input, 900).opened, "one identical hash is quiet");
    same_input.occurrences = 2;
    check(monitor.report(same_input, 1'000).opened, "two accounts on one input hash open a case");
  }

  { // EXC-06: the live-path guard — self-trade at once, wash on the fourth
    // alternating trade, reversal balanced, window respected.
    ImmutableAuditLog audit;
    CaseBook cases(audit);
    FraudMonitor monitor(cases);
    WashTradeGuard guard(monitor);

    const auto trade = [](const char* tx, const char* buyer, const char* seller, std::uint64_t at) {
      Trade t;
      t.tx_id = tx;
      t.game_id = "g-1";
      t.session_id = "s-1";
      t.buyer = buyer;
      t.seller = seller;
      t.share_id = "share-1";
      t.price_milli = 100'000;
      t.quantity = 1;
      t.at = at;
      LedgerRow out;
      out.account = buyer;
      out.delta = -100;
      LedgerRow in;
      in.account = seller;
      in.delta = 100;
      t.pokoin_rows = {out, in};
      return t;
    };

    const WashFinding self = guard.observe(trade("t0", "player:a", "player:a", 100), 100);
    check(self.flagged && self.self_trade && !self.case_id.empty(),
          "a self-trade flags at once and opens a case");
    const Transaction self_reversal = self.reversal("case-self", 200);
    check(self_reversal.rows.empty() ||
              [&] {
                std::int64_t sum = 0;
                for (const LedgerRow& row : self_reversal.rows) sum += row.delta;
                return sum == 0;
              }(),
          "the self-trade reversal is balanced");

    const WashFinding w1 = guard.observe(trade("t1", "player:a", "player:b", 2'000), 2'000);
    const WashFinding w2 = guard.observe(trade("t2", "player:b", "player:a", 3'000), 3'000);
    const WashFinding w3 = guard.observe(trade("t3", "player:a", "player:b", 4'000), 4'000);
    check(!w1.flagged && !w2.flagged && !w3.flagged, "fewer than four alternating trades stay quiet");
    const WashFinding w4 = guard.observe(trade("t4", "player:b", "player:a", 5'000), 5'000);
    check(w4.flagged && !w4.self_trade && !w4.case_id.empty(),
          "the fourth alternating trade flags the pair and opens a case");
    check(w4.evidence_tx_ids.size() == 4, "all four window trades are evidence");
    std::int64_t reversal_sum = 0;
    for (const ReversalEntry& entry : w4.reversal_entries) reversal_sum += entry.amount;
    check(reversal_sum == 0, "the wash reversal is balanced");

    // Outside the 24 h window the pair starts fresh: a same-shaped trade
    // after the window cannot ride the flagged group.
    const WashFinding later = guard.observe(trade("t5", "player:a", "player:b", 5'000 + kWashTradeWindowMs), 5'000 + kWashTradeWindowMs);
    check(!later.flagged, "a trade outside the window does not re-flag");
  }

  std::cout << "pokox_economy_fraud_test: all checks passed\n";
  return 0;
}
