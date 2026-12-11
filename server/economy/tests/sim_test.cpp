#include "poko/economy/sim/metrics.hpp"

#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void check(bool condition, std::string_view message) {
  if (!condition) {
    std::cerr << "SIM acceptance failed: " << message << '\n';
    std::exit(1);
  }
}

poko::economy::Transaction grant_tx(std::string tx_id, std::int64_t amount) {
  using namespace poko::economy;
  Transaction tx;
  tx.tx_id = std::move(tx_id);
  tx.idem_key = tx.tx_id;
  tx.type = TxType::weekly_grant;
  tx.rows = {
      {account_name(system_account("mint")), AccountType::system, -amount},
      {account_name(player_account("p-1")), AccountType::player, amount},
  };
  return tx;
}

}  // namespace

int main() {
  using namespace poko::economy;
  using namespace poko::economy::sim;

  // SIM-01: indexed production ledger and running totals.
  {
    SharedLedgerCore core;
    check(core.post(grant_tx("t-1", 1500)) == LedgerError::none,
          "SIM-01 first post accepted");
    check(core.post(grant_tx("t-1", 1500)) == LedgerError::duplicate_tx,
          "SIM-01 duplicate id still fails closed");
    check(core.post(grant_tx("", 1500)) == LedgerError::missing_tx_id,
          "SIM-01 missing id rejected");
    Transaction spend;
    spend.tx_id = "t-2";
    spend.type = TxType::asset_buy;
    spend.rows = {
        {account_name(player_account("p-1")), AccountType::player, -400},
        {account_name(developer_account("market")), AccountType::developer, 340},
        {account_name(void_account()), AccountType::void_account, 60},
    };
    check(core.post(spend) == LedgerError::none, "SIM-01 spend accepted");
    check(core.ledger().size() == 2, "SIM-01 rejected posts append nothing");
    check(core.ledger().verify("t-1") && core.ledger().verify("t-2"),
          "SIM-01 verify finds posted ids");
    check(!core.ledger().verify("t-3"), "SIM-01 verify rejects unknown ids");
    check(core.totals().minted == 1500 && core.totals().spent == 400 &&
              core.totals().sunk == 60 && core.totals().transactions == 2,
          "SIM-01 running totals track posts");
    check(core.totals_consistent(),
          "SIM-01 running totals equal a full ledger rescan");
    check(core.balance("player:p-1") == 1100, "SIM-01 balance derives from rows");
    check(core.conserved(), "SIM-01 core conserves");
  }

  const auto parsed = parse_scenario(
      "version=1\nseed=0xC0FFEE\nweeks=52\n"
      "agents.casual=40\nagents.active=20\nagents.developer=5\n"
      "agents.trader=6\nagents.farmer=3\nagents.whale=2\nagents.sinker=5\n"
      "rules.weeklyGrant=1500\nrules.payoutPer2Min=5\nrules.tax=15\n"
      "rules.supplyCap=100000000\nrules.antiFarmStrength=50\n");
  check(parsed.ok(), "SIM-02 canonical scenario parses");
  check(parsed.scenario.agents.total() == 81, "SIM-02 agent counts parse");
  check(!parse_scenario("seed=7\nunknown=1\n").ok(),
        "SIM-02 unknown fields fail closed");

  SeededRng first(parsed.scenario.seed);
  SeededRng second(parsed.scenario.seed);
  for (int index = 0; index < 100; ++index) {
    check(first.next_u64() == second.next_u64(), "SIM-02 same seed replays");
  }
  const auto checkpoint = first.state();
  auto restored = SeededRng::from_state(checkpoint[0], checkpoint[1]);
  check(first.next_u64() == restored.next_u64(), "SIM-02 state restores");

  for (const AgentType type : kAgentTypes) {
    AgentState state;
    state.type = type;
    state.ordinal = 1;
    state.balance = 100'000;
    SeededRng rng(1234 + static_cast<unsigned>(type));
    const AgentDecision decision = decide_week(parsed.scenario, state, rng, 1.0);
    check(decision.mint >= 0 && decision.spend >= 0 && decision.sink >= 0,
          "SIM-03 decisions are bounded");
  }

  const auto started = std::chrono::steady_clock::now();
  const SimulationResult a = run_scenario(parsed.scenario);
  const SimulationResult b = run_scenario(parsed.scenario);
  const auto elapsed = std::chrono::steady_clock::now() - started;
  check(a.completed && b.completed, "SIM-04 52-week loop completes");
  check(a.weeks.size() == 52 && b.weeks.size() == 52,
        "SIM-04 emits one record per week");
  check(a.final_balances == b.final_balances,
        "SIM-04 same seed gives same balances");
  for (std::size_t week = 0; week < a.weeks.size(); ++week) {
    check(a.weeks[week].rng_fingerprint == b.weeks[week].rng_fingerprint,
          "SIM-04 same seed gives same weekly actions");
    check(a.weeks[week].rate.rate == b.weeks[week].rate.rate,
          "SIM-04 same seed gives same rates");
  }

  const Metrics metrics = calculate_metrics(a);
  check(metrics.completed, "SIM-05 metrics see complete run");
  check(metrics.conserved, "SIM-01/SIM-05 ledger conservation holds");
  check(a.totals.conservation_total == 0, "SIM-01 production ledger sums to zero");
  check(metrics.minted > 0 && metrics.spent >= 0 && metrics.sunk >= 0,
        "SIM-05 reports totals");
  check(metrics.min_rate >= kRateFloor && metrics.max_rate <= kRateCeiling,
        "SIM-05 rate remains clamped");

  const auto elapsed_ms =
      std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
  std::cout << "SIM-04 two 52-week runs took " << elapsed_ms << " ms\n";
#if defined(__SANITIZE_ADDRESS__)
  constexpr auto kSimBudget = std::chrono::seconds(5);
#elif defined(__has_feature)
#if __has_feature(address_sanitizer)
  constexpr auto kSimBudget = std::chrono::seconds(5);
#else
  constexpr auto kSimBudget = std::chrono::seconds(1);
#endif
#else
  constexpr auto kSimBudget = std::chrono::seconds(1);
#endif
  check(elapsed < kSimBudget, "SIM-04 two 52-week runs finish under budget");

  std::cout << "SIM-01..05 acceptance passed\n";
  return 0;
}
