// SIM-04: deterministic weekly economy loop using production ledger/rate code.
// SIM-06: scheduled shocks scale the decisions after decide_week so the RNG
// stream is identical with and without events.
#pragma once

#include "poko/economy/sim/agents.hpp"
#include "poko/economy/sim/core.hpp"

#include <algorithm>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace poko::economy::sim {

struct WeekRecord {
  std::uint32_t week = 0;
  LedgerTotals totals;
  RateQuote rate;
  std::uint64_t rng_fingerprint = 0;
  ShockContext shock;
  bool operator==(const WeekRecord&) const = default;
};

struct SimulationResult {
  std::vector<WeekRecord> weeks;
  std::vector<std::int64_t> final_balances;
  LedgerTotals totals;
  bool conserved = false;
  bool completed = false;
};

namespace detail {

inline Transaction make_sim_transaction(std::uint32_t week,
                                        const AgentState& agent,
                                        const AgentDecision& decision) {
  Transaction tx;
  tx.tx_id = "sim:" + std::to_string(week) + ":" +
             std::string(name(agent.type)) + ":" + std::to_string(agent.ordinal);
  tx.idem_key = tx.tx_id;
  tx.created_at = week;
  tx.type = decision.mint > 0 ? TxType::weekly_grant : TxType::asset_buy;
  const std::string account = account_name(player_account(
      std::string(name(agent.type)) + "-" + std::to_string(agent.ordinal)));
  const std::int64_t sink = std::min(decision.sink, decision.spend);
  const std::int64_t transfer = decision.spend - sink;
  if (decision.mint > 0) {
    tx.rows.push_back({account_name(system_account("mint")), AccountType::system,
                       -decision.mint});
    tx.rows.push_back({account, AccountType::player, decision.mint});
  }
  if (decision.spend > 0) {
    tx.rows.push_back({account, AccountType::player, -decision.spend});
    if (transfer > 0) {
      tx.rows.push_back({account_name(developer_account("market")),
                         AccountType::developer, transfer});
    }
    if (sink > 0) {
      tx.rows.push_back({account_name(void_account()), AccountType::void_account,
                         sink});
    }
  }
  if (tx.rows.size() < 2) tx.tx_id.clear();
  return tx;
}

// SIM-06: scale one decision by the week's shock multipliers, then re-apply the
// same affordability clamps decide_week uses so a shocked agent cannot spend
// money it does not hold.
inline void apply_shock(AgentDecision& decision, const ShockContext& context,
                        const AgentState& agent) {
  if (!context.active) return;
  const std::uint32_t mint_percent = agent.type == AgentType::farmer
                                         ? context.farm_mint_percent
                                         : context.mint_percent;
  decision.mint = scale_percent(decision.mint, mint_percent);
  decision.spend = scale_percent(decision.spend, context.spend_percent);
  decision.trade_volume = scale_percent(decision.trade_volume, context.spend_percent);
  decision.sink = scale_percent(decision.sink, context.sink_percent);
  decision.spend = std::min(decision.spend,
                            std::max<std::int64_t>(0, agent.balance + decision.mint));
  decision.sink = std::min(decision.sink, decision.spend + decision.trade_volume);
}

inline std::vector<AgentState> make_agents(const Scenario& scenario) {
  std::vector<AgentState> agents;
  agents.reserve(static_cast<std::size_t>(scenario.agents.total()));
  for (const AgentType type : kAgentTypes) {
    for (std::uint32_t ordinal = 0; ordinal < count(scenario.agents, type); ++ordinal) {
      AgentState state;
      state.type = type;
      state.ordinal = ordinal;
      state.balance = type == AgentType::whale ? scenario.weekly_grant * 100 :
                      type == AgentType::sinker ? scenario.weekly_grant * 10 : 0;
      agents.push_back(state);
    }
  }
  return agents;
}

}  // namespace detail

inline SimulationResult run_scenario(const Scenario& scenario) {
  SimulationResult result;
  if (scenario.weeks == 0 || scenario.weeks > 520 ||
      scenario.agents.total() == 0 || scenario.agents.total() > 1'000'000) {
    return result;
  }
  SharedLedgerCore core;
  SeededRng rng(scenario.seed);
  std::vector<AgentState> agents = detail::make_agents(scenario);
  result.weeks.reserve(scenario.weeks);
  double rate = 1.0;
  for (std::uint32_t week = 1; week <= scenario.weeks; ++week) {
    const LedgerTotals before = core.totals();
    const ShockContext shock =
        shock_context(scenario.events, week, scenario.anti_farm_strength);
    for (AgentState& agent : agents) {
      AgentDecision decision = decide_week(scenario, agent, rng, rate);
      detail::apply_shock(decision, shock, agent);
      const Transaction tx = detail::make_sim_transaction(week, agent, decision);
      if (!tx.tx_id.empty() && !core.post_or_reject(tx)) return result;
      agent.balance += decision.mint - decision.spend;
      ++agent.age_weeks;
      agent.consecutive_active_weeks = decision.active
          ? agent.consecutive_active_weeks + 1
          : 0;
    }
    std::vector<std::int64_t> balances;
    balances.reserve(agents.size());
    for (const AgentState& agent : agents) balances.push_back(agent.balance);
    const LedgerTotals after = core.totals();
    LedgerTotals weekly = delta(before, after);
    weekly.circulating_supply = after.circulating_supply;
    RateInputs inputs = rate_inputs_from(weekly, gini_for_balances(balances),
                                        scenario.supply_cap);
    inputs.supply = after.circulating_supply;
    const RateQuote quote = compute_rate(inputs);
    rate = quote.rate;
    const auto state = rng.state();
    result.weeks.push_back({week, weekly, quote, state[0] ^ state[1], shock});
  }
  result.final_balances.reserve(agents.size());
  for (const AgentState& agent : agents) result.final_balances.push_back(agent.balance);
  result.totals = core.totals();
  result.conserved = core.conserved();
  result.completed = result.conserved && result.weeks.size() == scenario.weeks;
  return result;
}

// SIM-06: the same scenario with every scheduled event removed. The baseline a
// shocked run is measured against.
[[nodiscard]] inline Scenario without_events(Scenario scenario) {
  scenario.events.clear();
  return scenario;
}

}  // namespace poko::economy::sim
