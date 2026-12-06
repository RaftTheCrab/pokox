#include "poko/economy/prestige.hpp"

#include <algorithm>
#include <limits>

namespace poko::economy {

std::int64_t prestige_multiplier(std::int64_t prestige) {
  if (prestige <= 0) return kMultiplierScale;
  constexpr std::int64_t kMaxPrestige =
      (std::numeric_limits<std::int64_t>::max() - kMultiplierScale) /
      kPrestigeBonus;
  if (prestige > kMaxPrestige) return std::numeric_limits<std::int64_t>::max();
  return kMultiplierScale + kPrestigeBonus * prestige;
}

bool can_prestige(const PrestigeState& state) {
  return state.buns >= kMinPrestigeBuns;
}

PrestigeResult prestige_reset(const PrestigeState& state) {
  PrestigeResult result;
  result.state = state;
  result.multiplier = prestige_multiplier(state.prestige);
  if (!can_prestige(state)) return result;

  result.state.prestige = state.prestige + 1;
  result.state.buns = 0;
  result.state.level = 0;
  result.state.achievements =
      std::max(state.achievements, achievements_for(state.lifetime_buns));
  result.multiplier = prestige_multiplier(result.state.prestige);
  result.prestiged = true;
  return result;
}

std::int64_t scale_buns(std::int64_t base, std::int64_t multiplier) {
  if (base <= 0 || multiplier <= 0) return 0;
  constexpr std::int64_t kMax = std::numeric_limits<std::int64_t>::max();
  // Heavy scaling saturates rather than wraps.
  if (base > (kMax - kMultiplierScale / 2) / multiplier) return kMax;
  return (base * multiplier + kMultiplierScale / 2) / kMultiplierScale;
}

std::int64_t achievements_for(std::int64_t lifetime_buns) {
  std::int64_t unlocked = 0;
  for (const Achievement& achievement : kAchievements) {
    if (lifetime_buns >= achievement.lifetime_buns) ++unlocked;
  }
  return unlocked;
}

}  // namespace poko::economy
