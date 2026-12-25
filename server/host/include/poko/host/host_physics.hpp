#pragma once

// P1/P2/P3: host-authoritative kinematic character physics.
//
// Each arena slot owns one poko::physics::CharacterBody — the same shared
// capsule step the client predicts with (engine/physics/character_body) — so
// host and client resolve identical movement requests to identical positions
// (G2 parity). The validated p<k>_x / p<k>_z proposal is a movement *request*:
// the host walks the capsule toward it at the controller's move speed,
// collides with the floor, applies the shared rule-pack dynamics (gravity,
// hazard pushback, goal-pad impulse), and writes the resolved position back
// through PkbAuthority's recompute path so snapshots and projected hashes
// carry the server answer.
//
// Units: one physics unit is one centimetre, matching the pkB position
// fields, so positions round-trip without rescaling. Fixed-point math only
// — identical inputs give identical cm positions on every host.

#include <array>
#include <cstdint>

#include "poko/foundation/fixed.hpp"
#include "poko/physics/character_body.hpp"

namespace poko::host {

class HostPhysicsWorld {
 public:
  using Fixed = math::Fixed;

  static constexpr std::size_t kSlots = 4;
  static constexpr std::uint32_t kPlayerBody = 1;
  static constexpr std::int32_t kFloorHalfExtentCm =
      physics::CharacterRules{}.floor_half_extent_cm;
  // Capsule centre on the floor: half_length 30 + radius 40.
  static constexpr std::int32_t kRestHeightCm = physics::CharacterRules{}.rest_height_cm;
  // 1200 cm/s at a 30 Hz tick is the 40 cm/tick the schema velocity_cap allows.
  static constexpr std::int32_t kMoveSpeedCmPerSec =
      physics::CharacterRules{}.move_speed_cm_per_sec;

  struct StepResult {
    std::int64_t x = 0;
    std::int64_t z = 0;
  };

  // Default rules are the neutral P1 movement rules; pass arena_demo_rules()
  // (or a modified copy) for hazard/goal-pad dynamics.
  explicit HostPhysicsWorld(physics::CharacterRules rules = {}) : rules_(rules) {
    for (std::size_t i = 0; i < kSlots; ++i) bodies_[i] = physics::CharacterBody(rules_);
  }

  const physics::CharacterRules& rules() const noexcept { return rules_; }
  // Replaces the rule pack and reseats every slot capsule (call before ticks).
  void reset_rules(physics::CharacterRules rules) { *this = HostPhysicsWorld(rules); }

  // One host tick for `slot`: walks the capsule from the committed position
  // (cur_x, cur_z) toward the validated proposal (wish_x, wish_z) and stores
  // the resolved position in *out. A request shorter than a full move step
  // is honoured exactly (the resolved step vector is scaled to its length)
  // so physics never overshoots what the rules allowed; a zero request still
  // steps gravity and the rule-pack dynamics. Returns false only for an
  // out-of-range slot or null out.
  [[nodiscard]] bool step(std::size_t slot, std::int64_t cur_x, std::int64_t cur_z,
                          std::int64_t wish_x, std::int64_t wish_z, Fixed dt,
                          StepResult* out) {
    if (slot >= bodies_.size() || out == nullptr) return false;
    physics::CharacterBody::StepResult resolved;
    if (!bodies_[slot].step(cur_x, cur_z, wish_x, wish_z, dt, /*jump=*/false, &resolved)) {
      return false;
    }
    out->x = resolved.x_cm;
    out->z = resolved.z_cm;
    return true;
  }

  // P3: tick with a goal pad at (pad_x_cm, pad_z_cm) so the pad rules apply.
  [[nodiscard]] bool step_with_pad(std::size_t slot, std::int64_t cur_x, std::int64_t cur_z,
                                   std::int64_t wish_x, std::int64_t wish_z,
                                   std::int64_t pad_x_cm, std::int64_t pad_z_cm, Fixed dt,
                                   StepResult* out) {
    if (slot >= bodies_.size() || out == nullptr) return false;
    physics::CharacterBody::StepResult resolved;
    if (!bodies_[slot].step(cur_x, cur_z, wish_x, wish_z, dt, /*jump=*/false, pad_x_cm,
                            pad_z_cm, &resolved)) {
      return false;
    }
    out->x = resolved.x_cm;
    out->z = resolved.z_cm;
    return true;
  }

 private:
  physics::CharacterRules rules_;
  std::array<physics::CharacterBody, kSlots> bodies_{};
};

}  // namespace poko::host
