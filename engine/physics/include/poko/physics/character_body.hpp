#pragma once

// P2/P3: shared kinematic character body.
//
// One capsule walking on a floor box under the tested engine physics
// (SequentialImpulseSolver + CharacterController). The host authority tick
// (poko::host::HostPhysicsWorld) and the client prediction (DemoLoop) both
// call step() over the same centimetre coordinates with the same
// CharacterRules, so identical movement requests resolve to identical
// positions on both sides (G2 parity).
//
// P3 adds vertical state (gravity, jump, and respawn when a fall drops below
// respawn_below_cm) and the rule-pack dynamics: hazard_pushback_cm radial push
// inside hazard_radius_cm around the origin, and goal_pad_impulse_cm away from
// the pad centre inside goal_pad_radius_cm (goal_pad_jump_cm_per_sec lifts the
// capsule). Every magnitude comes from CharacterRules, the one rule-pack
// object hosts and clients share.

#include <cstdint>
#include <optional>
#include <vector>

#include "poko/foundation/fixed.hpp"
#include "poko/foundation/fixed_vec.hpp"
#include "poko/physics/character_controller.hpp"
#include "poko/physics/convex_shape.hpp"
#include "poko/physics/solver.hpp"

namespace poko::physics {

using math::Fixed;

// Rule-pack values for the arena character: centimetres, seconds and
// centimetres per tick. Defaults are the neutral P1 movement rules (no
// hazard or pad impulse); arena_demo_rules() is the v1 demo arena pack.
struct CharacterRules {
  std::int32_t move_speed_cm_per_sec = 1200;
  std::int32_t jump_speed_cm_per_sec = 500;
  std::int32_t gravity_cm_per_sec2 = 980;
  std::int32_t terminal_fall_cm_per_sec = 600;
  std::int32_t floor_half_extent_cm = 4096;
  std::int32_t rest_height_cm = 70;
  // A fall below this height (cm) respawns the capsule at the rest height.
  std::int32_t respawn_below_cm = -200;
  // P3 rule-pack dynamics, applied after the walk each step.
  std::int32_t hazard_radius_cm = 0;
  std::int32_t hazard_pushback_cm = 0;
  std::int32_t goal_pad_radius_cm = 0;
  std::int32_t goal_pad_impulse_cm = 0;
  std::int32_t goal_pad_jump_cm_per_sec = 0;
};

inline CharacterRules arena_demo_rules() {
  CharacterRules rules;
  rules.hazard_radius_cm = 125;
  rules.hazard_pushback_cm = 15;
  rules.goal_pad_radius_cm = 55;
  rules.goal_pad_impulse_cm = 20;
  rules.goal_pad_jump_cm_per_sec = 300;
  return rules;
}

class CharacterBody {
 public:
  struct StepResult {
    std::int64_t x_cm = 0;
    std::int64_t z_cm = 0;
    bool grounded = true;
    bool respawned = false;
    bool in_hazard = false;
    bool on_goal_pad = false;
  };

  CharacterBody(CharacterRules rules = {});

  const CharacterRules& rules() const noexcept { return rules_; }
  const CharacterParams& params() const noexcept { return params_; }

  // One tick: walks the capsule from (cur_x_cm, cur_z_cm) toward
  // (wish_x_cm, wish_z_cm) — a shorter request is honoured exactly, a longer
  // one is clamped to move_speed * dt along the same ray — then applies
  // gravity/jump and the rule-pack dynamics for a hazard pillar at the
  // origin. has_pad = false skips the goal-pad rules.
  [[nodiscard]] bool step(std::int64_t cur_x_cm, std::int64_t cur_z_cm,
                          std::int64_t wish_x_cm, std::int64_t wish_z_cm, Fixed dt,
                          bool jump, StepResult* out);
  // Same step with a goal pad centred at (pad_x_cm, pad_z_cm).
  [[nodiscard]] bool step(std::int64_t cur_x_cm, std::int64_t cur_z_cm,
                          std::int64_t wish_x_cm, std::int64_t wish_z_cm, Fixed dt,
                          bool jump, std::int64_t pad_x_cm, std::int64_t pad_z_cm,
                          StepResult* out);

  // Capsule centre height above the floor plane (cm) and grounded state
  // after the last step.
  Fixed height_cm() const noexcept;
  bool grounded() const noexcept { return grounded_; }
  Fixed vertical_speed_cm_per_sec() const noexcept;

 private:
  static constexpr std::uint32_t kBodyIndex = 1;

  bool step_impl(std::int64_t cur_x_cm, std::int64_t cur_z_cm, std::int64_t wish_x_cm,
                 std::int64_t wish_z_cm, Fixed dt, bool jump, bool has_pad,
                 std::int64_t pad_x_cm, std::int64_t pad_z_cm, StepResult* out);
  void place(Fixed x, Fixed z, bool fresh_controller);
  void build_floor(Fixed x, Fixed z);
  static CharacterParams make_params(const CharacterRules& rules);

  CharacterRules rules_;
  CharacterParams params_;
  std::vector<ConvexShape> colliders_;
  SequentialImpulseSolver solver_;
  std::optional<CharacterController> controller_;
  bool grounded_ = true;
};

}  // namespace poko::physics
