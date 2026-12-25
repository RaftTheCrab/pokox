#include "poko/physics/character_body.hpp"

#include <algorithm>
#include <optional>

namespace poko::physics {
namespace {

using math::Fixed;
using math::FixedVec3;

std::int64_t round_cm(Fixed v) noexcept {
  const std::int64_t raw = v.raw();
  return raw >= 0 ? (raw + 32768) / 65536 : -((-raw + 32768) / 65536);
}

Fixed cm(std::int64_t v) noexcept {
  return Fixed::from_int(static_cast<std::int32_t>(v));
}

// Unit radial from (cx, cz) to (px, pz); a point exactly on the centre falls
// back to +x so the push is deterministic.
void radial_unit(Fixed px, Fixed pz, Fixed cx, Fixed cz, Fixed* out_x, Fixed* out_z) {
  const Fixed dx = px - cx;
  const Fixed dz = pz - cz;
  const Fixed r = math::length(FixedVec3{dx, Fixed::zero(), dz});
  *out_x = Fixed::one();
  *out_z = Fixed::zero();
  if (r.is_zero()) return;
  if (const auto ux = math::divide(dx, r)) *out_x = *ux;
  if (const auto uz = math::divide(dz, r)) *out_z = *uz;
}

}  // namespace

CharacterBody::CharacterBody(CharacterRules rules)
    : rules_(rules), params_(make_params(rules)) {}

// The narrowphase recentres and rescales its local frame around the overlap
// AABB, so colliding the capsule against the whole 80 m floor box would
// quantise contact depth to ~0.25 cm (the frame shift grows with the box).
// Instead each step exposes a small patch of the same y = 0 floor directly
// under the capsule; the capsule travels at most one move step (<= 40 cm)
// per tick and the patch is kFloorPatchHalfExtentCm wide, so the patch always
// covers the tick's motion. Outside the floor extents there is no patch and
// the capsule falls (gravity + respawn).
void CharacterBody::build_floor(Fixed x, Fixed z) {
  colliders_.clear();
  const Fixed limit = Fixed::from_int(rules_.floor_half_extent_cm);
  if (x < -limit || x > limit || z < -limit || z > limit) return;
  constexpr std::int32_t kFloorPatchHalfExtentCm = 128;
  const Fixed hx = Fixed::from_int(kFloorPatchHalfExtentCm);
  const Fixed top = Fixed::zero();
  const Fixed bot = Fixed::from_int(-100);
  std::vector<FixedVec3> v{{x - hx, bot, z - hx}, {x + hx, bot, z - hx}, {x + hx, bot, z + hx},
                           {x - hx, bot, z + hx}, {x - hx, top, z - hx}, {x + hx, top, z - hx},
                           {x + hx, top, z + hx}, {x - hx, top, z + hx}};
  colliders_.push_back(ConvexShape(std::move(v), Fixed::zero()));
}

CharacterParams CharacterBody::make_params(const CharacterRules& rules) {
  CharacterParams p;
  p.radius = Fixed::from_int(40);
  p.half_length = Fixed::from_int(30);
  p.move_speed = Fixed::from_int(rules.move_speed_cm_per_sec);
  p.jump_speed = Fixed::from_int(rules.jump_speed_cm_per_sec);
  p.gravity = Fixed::from_int(rules.gravity_cm_per_sec2);
  p.terminal_speed = Fixed::from_int(-rules.terminal_fall_cm_per_sec);
  p.ground_distance = Fixed::from_int(100);
  p.step_height = Fixed::from_int(25);
  p.slope_cos = Fixed::from_raw(46341);
  p.max_depenetration = Fixed::from_int(20);
  return p;
}

void CharacterBody::place(Fixed x, Fixed z, bool fresh_controller) {
  SimBody body;
  body.index = kBodyIndex;
  body.position = {x, Fixed::from_int(rules_.rest_height_cm), z};
  body.inv_mass = Fixed::zero();
  body.kinematic = true;
  solver_.upsert_body(body);
  if (fresh_controller) controller_.emplace(kBodyIndex, params_);
}

bool CharacterBody::step(std::int64_t cur_x_cm, std::int64_t cur_z_cm,
                         std::int64_t wish_x_cm, std::int64_t wish_z_cm, Fixed dt,
                         bool jump, StepResult* out) {
  return step_impl(cur_x_cm, cur_z_cm, wish_x_cm, wish_z_cm, dt, jump, /*has_pad=*/false,
                   0, 0, out);
}

bool CharacterBody::step(std::int64_t cur_x_cm, std::int64_t cur_z_cm,
                         std::int64_t wish_x_cm, std::int64_t wish_z_cm, Fixed dt,
                         bool jump, std::int64_t pad_x_cm, std::int64_t pad_z_cm,
                         StepResult* out) {
  return step_impl(cur_x_cm, cur_z_cm, wish_x_cm, wish_z_cm, dt, jump, /*has_pad=*/true,
                   pad_x_cm, pad_z_cm, out);
}

bool CharacterBody::step_impl(std::int64_t cur_x_cm, std::int64_t cur_z_cm,
                              std::int64_t wish_x_cm, std::int64_t wish_z_cm, Fixed dt,
                              bool jump, bool has_pad, std::int64_t pad_x_cm,
                              std::int64_t pad_z_cm, StepResult* out) {
  if (out == nullptr) return false;
  *out = StepResult{cur_x_cm, cur_z_cm};
  const FixedVec3 cur{cm(cur_x_cm), Fixed::zero(), cm(cur_z_cm)};
  if (!controller_) {
    place(cur.x, cur.z, /*fresh_controller=*/true);
  } else if (const SimBody* body = solver_.find_body(kBodyIndex); body == nullptr) {
    place(cur.x, cur.z, /*fresh_controller=*/true);
  } else if (round_cm(body->position.x) != cur_x_cm ||
             round_cm(body->position.z) != cur_z_cm) {
    // The position moved outside a step (seat, reset or an outside write):
    // reseat the capsule on the given spot.
    place(cur.x, cur.z, /*fresh_controller=*/true);
  }

  CharacterController& cc = *controller_;
  const FixedVec3 wish{cm(wish_x_cm) - cur.x, Fixed::zero(), cm(wish_z_cm) - cur.z};
  const Fixed requested = math::length(wish);

  build_floor(cur.x, cur.z);
  cc.update(solver_, dt, wish, jump, colliders_);
  grounded_ = cc.grounded();
  solver_.begin_step();
  if (const SimBody* body = solver_.find_body(kBodyIndex)) {
    const ConvexShape capsule = CharacterController::capsule_at(body->position, cc.params());
    for (const ConvexShape& collider : colliders_) {
      const ContactManifold m = collide(capsule, collider);
      if (!m.touching || m.count == 0) continue;
      ContactConstraint con;
      con.key = 1; // one floor collider: a stable warm-start key
      con.body_a = kBodyIndex;
      con.body_b = 0; // dummy static partner; im_sum = 0 -> skipped
      con.normal = m.normal;
      con.point_a = m.points[0].point_a;
      con.point_b = m.points[0].point_b;
      con.depth = m.depth;
      solver_.add_contact(con);
    }
  }
  solver_.solve(dt);
  solver_.integrate(dt);
  cc.resolve(solver_, colliders_);

  const SimBody* after = solver_.find_body(kBodyIndex);
  if (after == nullptr) return false;
  SimBody settled = *after;
  FixedVec3 delta{after->position.x - cur.x, Fixed::zero(), after->position.z - cur.z};
  const Fixed moved = math::length(delta);
  if (moved > requested) {
    const std::optional<Fixed> scale = math::divide(requested, moved);
    if (scale.has_value()) {
      delta.x *= *scale;
      delta.z *= *scale;
    }
  }
  Fixed px = cur.x + delta.x;
  Fixed pz = cur.z + delta.z;

  // P3 rule-pack dynamics: hazard pushback around the origin, then the goal
  // pad impulse/jump. Radii and magnitudes come from the shared rules.
  if (rules_.hazard_radius_cm > 0) {
    const Fixed r = math::length(FixedVec3{px, Fixed::zero(), pz});
    if (r <= Fixed::from_int(rules_.hazard_radius_cm)) {
      out->in_hazard = true;
      if (rules_.hazard_pushback_cm > 0) {
        Fixed ux = Fixed::one();
        Fixed uz = Fixed::zero();
        if (!r.is_zero()) {
          radial_unit(px, pz, Fixed::zero(), Fixed::zero(), &ux, &uz);
        }
        const Fixed push = Fixed::from_int(rules_.hazard_pushback_cm);
        px += ux * push;
        pz += uz * push;
      }
    }
  }
  bool pad_jump = false;
  if (has_pad && rules_.goal_pad_radius_cm > 0) {
    const Fixed pad_x = cm(pad_x_cm);
    const Fixed pad_z = cm(pad_z_cm);
    const Fixed r = math::length(FixedVec3{px - pad_x, Fixed::zero(), pz - pad_z});
    if (r <= Fixed::from_int(rules_.goal_pad_radius_cm)) {
      out->on_goal_pad = true;
      if (rules_.goal_pad_impulse_cm > 0) {
        Fixed ux = Fixed::one();
        Fixed uz = Fixed::zero();
        radial_unit(px, pz, pad_x, pad_z, &ux, &uz);
        const Fixed push = Fixed::from_int(rules_.goal_pad_impulse_cm);
        px += ux * push;
        pz += uz * push;
      }
      pad_jump = rules_.goal_pad_jump_cm_per_sec > 0;
    }
  }

  out->x_cm = round_cm(px);
  out->z_cm = round_cm(pz);
  // Snap the capsule to the rounded cm so the next tick's position equals the
  // body position and no reseat is needed.
  settled.position.x = cm(out->x_cm);
  settled.position.z = cm(out->z_cm);
  if (pad_jump) {
    const Fixed lift = Fixed::from_int(rules_.goal_pad_jump_cm_per_sec);
    if (settled.velocity.y < lift) settled.velocity.y = lift;
  }
  // P3: gravity fall past the kill height respawns at the rest height.
  if (rules_.respawn_below_cm < rules_.rest_height_cm &&
      settled.position.y < Fixed::from_int(rules_.respawn_below_cm)) {
    settled.position.y = Fixed::from_int(rules_.rest_height_cm);
    settled.velocity = FixedVec3::zero();
    out->respawned = true;
  }
  solver_.upsert_body(settled);
  out->grounded = grounded_;
  return true;
}

Fixed CharacterBody::height_cm() const noexcept {
  const SimBody* body = solver_.find_body(kBodyIndex);
  return body != nullptr ? body->position.y : Fixed::from_int(rules_.rest_height_cm);
}

Fixed CharacterBody::vertical_speed_cm_per_sec() const noexcept {
  const SimBody* body = solver_.find_body(kBodyIndex);
  return body != nullptr ? body->velocity.y : Fixed::zero();
}

}  // namespace poko::physics
