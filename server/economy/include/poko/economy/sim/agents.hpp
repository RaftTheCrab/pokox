// SIM-03: deterministic weekly behavior for the seven economy agent types.
#pragma once

#include "poko/economy/sim/scenario.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <string_view>

namespace poko::economy::sim {

enum class AgentType : std::uint8_t {
  casual,
  active,
  developer,
  trader,
  farmer,
  whale,
  sinker,
};

inline constexpr std::array<AgentType, 7> kAgentTypes{
    AgentType::casual, AgentType::active, AgentType::developer,
    AgentType::trader, AgentType::farmer, AgentType::whale,
    AgentType::sinker};

[[nodiscard]] inline std::string_view name(AgentType type) {
  switch (type) {
    case AgentType::casual: return "casual";
    case AgentType::active: return "active";
    case AgentType::developer: return "developer";
    case AgentType::trader: return "trader";
    case AgentType::farmer: return "farmer";
    case AgentType::whale: return "whale";
    case AgentType::sinker: return "sinker";
  }
  return "unknown";
}

[[nodiscard]] inline std::uint32_t count(AgentCounts counts, AgentType type) {
  switch (type) {
    case AgentType::casual: return counts.casual;
    case AgentType::active: return counts.active;
    case AgentType::developer: return counts.developer;
    case AgentType::trader: return counts.trader;
    case AgentType::farmer: return counts.farmer;
    case AgentType::whale: return counts.whale;
    case AgentType::sinker: return counts.sinker;
  }
  return 0;
}

struct AgentDecision {
  std::int64_t mint = 0;
  std::int64_t spend = 0;
  std::int64_t sink = 0;
  std::int64_t trade_volume = 0;
  std::uint32_t fraud_risk = 0;
  bool active = false;
  bool operator==(const AgentDecision&) const = default;
};

struct AgentState {
  AgentType type = AgentType::casual;
  std::uint32_t ordinal = 0;
  std::int64_t balance = 0;
  std::uint32_t age_weeks = 0;
  std::uint32_t consecutive_active_weeks = 0;
};

[[nodiscard]] inline std::int64_t percentage(std::int64_t amount,
                                             std::uint32_t percent) {
  if (amount <= 0 || percent == 0) return 0;
  return (amount * static_cast<std::int64_t>(percent) + 50) / 100;
}

[[nodiscard]] inline AgentDecision decide_week(const Scenario& scenario,
                                               AgentState state,
                                               SeededRng& rng,
                                               double rate) {
  AgentDecision decision;
  const std::int64_t grant = std::max<std::int64_t>(
      0, static_cast<std::int64_t>(scenario.weekly_grant * rate + 0.5));
  const auto chance = [&rng](std::uint32_t percent) {
    return rng.bounded(100) < percent;
  };
  switch (state.type) {
    case AgentType::casual:
      decision.active = chance(55);
      decision.mint = decision.active ? grant : 0;
      decision.spend = percentage(state.balance + decision.mint, chance(20) ? 12 : 3);
      decision.sink = percentage(decision.spend, scenario.tax_percent);
      break;
    case AgentType::active:
      decision.active = chance(92);
      decision.mint = decision.active ? grant + 14 * scenario.payout_per_2min : 0;
      decision.spend = percentage(state.balance + decision.mint, 18 + rng.bounded(13));
      decision.sink = percentage(decision.spend, scenario.tax_percent);
      break;
    case AgentType::developer:
      decision.active = chance(85);
      decision.mint = decision.active ? 28 * scenario.payout_per_2min : 0;
      decision.spend = percentage(state.balance + decision.mint, 8);
      decision.sink = percentage(decision.spend, scenario.tax_percent);
      break;
    case AgentType::trader:
      decision.active = chance(88);
      decision.trade_volume = percentage(state.balance + grant, 35 + rng.bounded(31));
      decision.spend = percentage(decision.trade_volume, 6);
      decision.sink = percentage(decision.trade_volume, scenario.tax_percent);
      break;
    case AgentType::farmer: {
      decision.active = chance(98);
      const std::uint32_t evasion = 25 + rng.bounded(61);
      const std::uint32_t caught = std::min<std::uint32_t>(100, scenario.anti_farm_strength > evasion ? scenario.anti_farm_strength - evasion : 0);
      decision.mint = decision.active && !chance(caught) ? grant * 4 : grant / 4;
      decision.spend = percentage(decision.mint, 2);
      decision.sink = percentage(decision.spend, scenario.tax_percent);
      decision.fraud_risk = std::min<std::uint32_t>(100, 40 + evasion / 2);
      break;
    }
    case AgentType::whale:
      decision.active = chance(75);
      decision.trade_volume = percentage(state.balance, 20 + rng.bounded(31));
      decision.spend = percentage(state.balance, decision.active ? 12 : 2);
      decision.sink = percentage(decision.spend + decision.trade_volume, scenario.tax_percent);
      break;
    case AgentType::sinker:
      decision.active = chance(90);
      decision.mint = decision.active ? grant : 0;
      decision.spend = percentage(state.balance + decision.mint, 45 + rng.bounded(36));
      decision.sink = percentage(decision.spend, 75);
      break;
  }
  decision.spend = std::min(decision.spend, std::max<std::int64_t>(0, state.balance + decision.mint));
  decision.sink = std::min(decision.sink, decision.spend + decision.trade_volume);
  return decision;
}

}  // namespace poko::economy::sim
