#include "poko/shell/match_state.hpp"

#include <cmath>

namespace poko::shell {
namespace {

constexpr double kTickHz = 60.0;
constexpr double kArenaLimit = 7.9;  // the 16 m arena's playable half-width

double clamp_arena(double value) {
  if (value > kArenaLimit) return kArenaLimit;
  if (value < -kArenaLimit) return -kArenaLimit;
  return value;
}

}  // namespace

void MatchState::start(const MatchConfig& config, std::uint32_t seed) noexcept {
  config_ = config;
  seed_ = seed;
  rng_ = seed * 2654435761u + 1u;
  bot_x_ = config.bot_spawn_x;
  bot_z_ = config.bot_spawn_z;
  bot_yaw_ = 0.0;
  player_goals_ = 0;
  bot_goals_ = 0;
  ticks_left_ = config.duration_ticks;
  contact_cooldown_ = 0;
  player_on_pad_ = false;
  bot_on_pad_ = false;
  health_ = 100.0;
  outcome_ = MatchOutcome::running;
}

double MatchState::next_wobble() noexcept {
  rng_ = rng_ * 1664525u + 1013904223u;
  const double unit = static_cast<double>(rng_ >> 8) / 16777216.0;  // [0, 1)
  return (unit * 2.0 - 1.0) * config_.bot_wobble;
}

void MatchState::finish() noexcept {
  if (player_goals_ > bot_goals_) {
    outcome_ = MatchOutcome::player_won;
  } else if (bot_goals_ > player_goals_) {
    outcome_ = MatchOutcome::bot_won;
  } else {
    outcome_ = MatchOutcome::draw;
  }
}

MatchTickResult MatchState::step(double player_x, double player_z, double pad_x, double pad_z,
                                 bool hazard) noexcept {
  MatchTickResult result;
  if (outcome_ != MatchOutcome::running) return result;

  const double r = config_.pad_radius;
  const bool player_on = std::fabs(player_x - pad_x) <= r && std::fabs(player_z - pad_z) <= r;
  const bool bot_on = std::fabs(bot_x_ - pad_x) <= r && std::fabs(bot_z_ - pad_z) <= r;

  // The bot races the player to the pad, with a deterministic steering wobble
  // so its path is never a straight line but always the same one.
  const double dx = pad_x - bot_x_;
  const double dz = pad_z - bot_z_;
  const double distance = std::sqrt(dx * dx + dz * dz);
  if (distance > 1e-6) {
    const double base_yaw = std::atan2(dx, dz);
    const double yaw = base_yaw + next_wobble();
    const double step = config_.bot_speed / kTickHz;
    bot_x_ = clamp_arena(bot_x_ + std::sin(yaw) * step);
    bot_z_ = clamp_arena(bot_z_ + std::cos(yaw) * step);
    bot_yaw_ = base_yaw;
  }

  if (contact_cooldown_ > 0) --contact_cooldown_;
  const bool cooled = contact_cooldown_ == 0;
  if (cooled && player_on && !player_on_pad_) {
    ++player_goals_;
    result.player_goal = true;
    contact_cooldown_ = config_.goal_cooldown_ticks;
  } else if (cooled && bot_on && !bot_on_pad_) {
    ++bot_goals_;
    result.bot_goal = true;
    contact_cooldown_ = config_.goal_cooldown_ticks;
  }
  player_on_pad_ = player_on;
  bot_on_pad_ = bot_on;

  // The pillar drains; standing outside it regenerates. Hitting zero hands the
  // bot a goal and refills, the demo's respawn.
  if (hazard) {
    health_ -= config_.drain_per_second / kTickHz;
  } else {
    health_ += config_.regen_per_second / kTickHz;
  }
  if (health_ > 100.0) health_ = 100.0;
  if (health_ <= 0.0) {
    health_ = 100.0;
    if (contact_cooldown_ == 0) {
      ++bot_goals_;
      result.bot_goal = true;
      contact_cooldown_ = config_.goal_cooldown_ticks;
    }
  }

  if (player_goals_ >= config_.goals_to_win || bot_goals_ >= config_.goals_to_win) {
    finish();
  } else if (--ticks_left_ <= 0) {
    ticks_left_ = 0;
    finish();
  }
  result.finished = outcome_ != MatchOutcome::running;
  return result;
}

const char* MatchState::format_clock(int ticks_left, char (&buffer)[16]) noexcept {
  const int total_seconds = (ticks_left + 59) / 60;
  const int minutes = total_seconds / 60;
  const int seconds = total_seconds % 60;
  buffer[0] = static_cast<char>('0' + (minutes / 10) % 10);
  buffer[1] = static_cast<char>('0' + minutes % 10);
  buffer[2] = ':';
  buffer[3] = static_cast<char>('0' + (seconds / 10) % 10);
  buffer[4] = static_cast<char>('0' + seconds % 10);
  buffer[5] = '\0';
  return buffer;
}

}  // namespace poko::shell
