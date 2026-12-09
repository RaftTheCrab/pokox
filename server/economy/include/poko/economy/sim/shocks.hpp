// SIM-06: scheduled economy shock events and their per-week multipliers.
// Shocks never touch the RNG stream: decide_week runs exactly as it would in an
// event-free scenario and the resulting amounts are scaled afterwards, so a
// scenario with no events replays byte-identically to the SIM-04 baseline.
#pragma once

#include <algorithm>
#include <cstdint>
#include <limits>
#include <string_view>
#include <vector>

namespace poko::economy::sim {

enum class ShockType : std::uint8_t {
  none,
  viral_game,   // a hit game pulls in play payouts and spending
  farm_wave,    // coordinated farming, damped by antiFarmStrength
  sink_outage,  // cosmetics or server rent stop draining the economy
};

inline constexpr std::uint32_t kMaxShockEvents = 32;
inline constexpr std::uint32_t kMaxShockMagnitude = 1000;
inline constexpr std::uint32_t kMaxShockDuration = 52;
inline constexpr std::uint32_t kMaxShockPercent = 2000;

[[nodiscard]] inline std::string_view name(ShockType type) {
  switch (type) {
    case ShockType::none: return "none";
    case ShockType::viral_game: return "viralGame";
    case ShockType::farm_wave: return "farmWave";
    case ShockType::sink_outage: return "sinkOutage";
  }
  return "none";
}

[[nodiscard]] inline ShockType shock_from_name(std::string_view text) {
  if (text == "viralGame" || text == "viral_game") return ShockType::viral_game;
  if (text == "farmWave" || text == "farm_wave") return ShockType::farm_wave;
  if (text == "sinkOutage" || text == "sink_outage") return ShockType::sink_outage;
  return ShockType::none;
}

struct ShockEvent {
  std::uint32_t week = 0;  // first affected week, 1-based
  ShockType type = ShockType::none;
  std::uint32_t magnitude_percent = 100;  // 100 = one extra multiple of the base
  std::uint32_t duration_weeks = 1;
  bool operator==(const ShockEvent&) const = default;
};

// Multipliers applied to one week of agent decisions.
struct ShockContext {
  std::uint32_t mint_percent = 100;
  std::uint32_t spend_percent = 100;
  std::uint32_t sink_percent = 100;
  std::uint32_t farm_mint_percent = 100;
  bool active = false;
  bool operator==(const ShockContext&) const = default;
};

[[nodiscard]] inline std::uint32_t shock_duration(const ShockEvent& event) {
  return event.duration_weeks == 0
             ? 1U
             : std::min(event.duration_weeks, kMaxShockDuration);
}

[[nodiscard]] inline std::uint32_t shock_end_week(const ShockEvent& event) {
  return event.week == 0 ? 0U : event.week + shock_duration(event) - 1U;
}

[[nodiscard]] inline bool covers(const ShockEvent& event, std::uint32_t week) {
  if (event.type == ShockType::none || event.week == 0) return false;
  return week >= event.week && week <= shock_end_week(event);
}

[[nodiscard]] inline ShockContext shock_context(
    const std::vector<ShockEvent>& events, std::uint32_t week,
    std::uint32_t anti_farm_strength) {
  ShockContext context;
  const std::uint32_t defence = std::min<std::uint32_t>(100, anti_farm_strength);
  for (const ShockEvent& event : events) {
    if (!covers(event, week)) continue;
    const std::uint32_t magnitude =
        std::min(event.magnitude_percent, kMaxShockMagnitude);
    context.active = true;
    switch (event.type) {
      case ShockType::viral_game:
        context.mint_percent += magnitude;
        context.spend_percent += magnitude / 2U;
        break;
      case ShockType::farm_wave:
        context.farm_mint_percent += magnitude * (100U - defence) / 100U;
        break;
      case ShockType::sink_outage:
        context.sink_percent -= std::min(context.sink_percent, magnitude);
        break;
      case ShockType::none:
        break;
    }
  }
  context.mint_percent = std::min(context.mint_percent, kMaxShockPercent);
  context.spend_percent = std::min(context.spend_percent, kMaxShockPercent);
  context.sink_percent = std::min(context.sink_percent, kMaxShockPercent);
  context.farm_mint_percent =
      std::min(context.farm_mint_percent, kMaxShockPercent);
  return context;
}

// Round-half-up integer scaling. Saturates instead of overflowing so a hostile
// scenario cannot produce undefined behaviour.
[[nodiscard]] inline std::int64_t scale_percent(std::int64_t amount,
                                                std::uint32_t percent) {
  if (amount <= 0 || percent == 0) return 0;
  if (percent == 100) return amount;
  const std::int64_t factor =
      static_cast<std::int64_t>(std::min(percent, kMaxShockPercent));
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
  if (amount > (kMax - 50) / factor) return amount;
  return (amount * factor + 50) / 100;
}

}  // namespace poko::economy::sim
