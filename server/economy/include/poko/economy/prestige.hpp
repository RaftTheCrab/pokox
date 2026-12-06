// GAME-04: prestige and achievements (plan 02). A prestige reset spends the
// bakery's buns and level and banks a permanent permille multiplier. Pokoins
// are not part of the state and are never touched by a reset (GAME-03);
// achievements and lifetime buns survive it.
#pragma once

#include <cstdint>
#include <string_view>

namespace poko::economy {

// Multipliers are permille integers so payouts stay exact: 1000 == 1.0x.
inline constexpr std::int64_t kMultiplierScale = 1'000;
inline constexpr std::int64_t kPrestigeBonus = 250;
inline constexpr std::int64_t kMinPrestigeBuns = 10'000;

struct PrestigeState {
  std::int64_t prestige = 0;
  std::int64_t buns = 0;
  std::int64_t level = 0;
  std::int64_t lifetime_buns = 0;
  std::int64_t achievements = 0;
};

// 1.0x at zero prestiges, +0.25x per reset.
[[nodiscard]] std::int64_t prestige_multiplier(std::int64_t prestige);

// A reset needs at least kMinPrestigeBuns in the bank.
[[nodiscard]] bool can_prestige(const PrestigeState& state);

struct PrestigeResult {
  PrestigeState state;
  std::int64_t multiplier = kMultiplierScale;
  bool prestiged = false;
};

// Buns and level go to zero, prestige goes up one, multiplier is recomputed.
// Lifetime buns and achievements are carried over unchanged.
[[nodiscard]] PrestigeResult prestige_reset(const PrestigeState& state);

// Applies a permille multiplier with half-up rounding, saturating on overflow.
[[nodiscard]] std::int64_t scale_buns(std::int64_t base,
                                      std::int64_t multiplier);

struct Achievement {
  std::string_view id;
  std::int64_t lifetime_buns;
};

inline constexpr Achievement kAchievements[] = {
    {"buns_1k", 1'000},
    {"buns_10k", 10'000},
    {"buns_100k", 100'000},
};

// Number of achievement tiers reached by the given lifetime buns.
[[nodiscard]] std::int64_t achievements_for(std::int64_t lifetime_buns);

}  // namespace poko::economy
