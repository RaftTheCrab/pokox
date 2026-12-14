#pragma once

#include <cstdint>

namespace poko::shell {

// RC-1 Phase 3: the demo match layered over the Mute rule. The rule stays the
// scoring truth for pad contact (per-tick points); MatchState turns contacts
// into goals, runs the clock and the bot, and decides the outcome. Pure data:
// no engine types, so the determinism check runs headlessly.
struct MatchConfig {
  int duration_ticks = 3600;       // 60 s at 60 Hz
  int goals_to_win = 3;            // first to this wins early
  int goal_cooldown_ticks = 90;    // one goal per contact, 1.5 s minimum
  double pad_radius = 0.55;        // the rule's scoring radius
  double bot_speed = 4.1;          // m/s; the player walks 4.5
  double bot_wobble = 0.35;        // steering wobble amplitude, radians
  double bot_spawn_x = 0.0;        // clear of the pillar at the origin
  double bot_spawn_z = 6.0;
  double hazard_radius = 1.25;     // the pillar at the origin pushes the player out
  double drain_per_second = 30.0;  // health lost per second inside the pillar
  double regen_per_second = 8.0;   // health regained per second outside it
};

enum class MatchOutcome : std::uint8_t {
  running,
  player_won,
  bot_won,
  draw,
};

struct MatchTickResult {
  bool player_goal = false;
  bool bot_goal = false;
  bool finished = false;  // the match ended on this tick
};

class MatchState {
 public:
  void start(const MatchConfig& config, std::uint32_t seed) noexcept;

  // Advances one 60 Hz tick. Positions are world metres; `hazard` is true when
  // the player stands inside the pillar's push radius this tick.
  MatchTickResult step(double player_x, double player_z, double pad_x, double pad_z,
                       bool hazard) noexcept;

  // The bot pose to write into the world this tick (after step).
  [[nodiscard]] double bot_x() const noexcept { return bot_x_; }
  [[nodiscard]] double bot_z() const noexcept { return bot_z_; }
  [[nodiscard]] double bot_yaw() const noexcept { return bot_yaw_; }

  [[nodiscard]] int player_goals() const noexcept { return player_goals_; }
  [[nodiscard]] int bot_goals() const noexcept { return bot_goals_; }
  [[nodiscard]] int ticks_left() const noexcept { return ticks_left_; }
  [[nodiscard]] double health() const noexcept { return health_; }
  [[nodiscard]] MatchOutcome outcome() const noexcept { return outcome_; }
  [[nodiscard]] bool running() const noexcept { return outcome_ == MatchOutcome::running; }

  // "0:47" — the HUD clock.
  [[nodiscard]] static const char* format_clock(int ticks_left, char (&buffer)[16]) noexcept;

 private:
  MatchConfig config_{};
  std::uint32_t seed_ = 0;
  std::uint32_t rng_ = 0;
  double bot_x_ = 0.0;
  double bot_z_ = 0.0;
  double bot_yaw_ = 0.0;
  int player_goals_ = 0;
  int bot_goals_ = 0;
  int ticks_left_ = 0;
  int contact_cooldown_ = 0;
  bool player_on_pad_ = false;
  bool bot_on_pad_ = false;
  double health_ = 100.0;
  MatchOutcome outcome_ = MatchOutcome::running;

  [[nodiscard]] double next_wobble() noexcept;
  void finish() noexcept;
};

}  // namespace poko::shell
