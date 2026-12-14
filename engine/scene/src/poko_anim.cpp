#include "poko/scene/poko_anim.hpp"

#include <algorithm>
#include <cmath>

namespace poko::scene {
namespace {

float lerp(float a, float b, float t) noexcept { return a + (b - a) * t; }

AnimTransform lerp_transform(const AnimTransform& a, const AnimTransform& b, float t) noexcept {
  AnimTransform out;
  for (int i = 0; i < 3; ++i) {
    out.translation[i] = lerp(a.translation[i], b.translation[i], t);
    out.scale[i] = lerp(a.scale[i], b.scale[i], t);
  }
  float dot = 0.0f;
  for (int i = 0; i < 4; ++i) dot += a.rotation_xyzw[i] * b.rotation_xyzw[i];
  const float sign = dot < 0.0f ? -1.0f : 1.0f;
  float len_sq = 0.0f;
  for (int i = 0; i < 4; ++i) {
    const float v = lerp(a.rotation_xyzw[i], b.rotation_xyzw[i] * sign, t);
    out.rotation_xyzw[i] = v;
    len_sq += v * v;
  }
  const float inv = len_sq > 1e-8f ? 1.0f / std::sqrt(len_sq) : 1.0f;
  for (int i = 0; i < 4; ++i) out.rotation_xyzw[i] *= inv;
  return out;
}

std::array<float, 16> trs_to_mat4(const AnimTransform& trs) noexcept {
  const float x = trs.rotation_xyzw[0];
  const float y = trs.rotation_xyzw[1];
  const float z = trs.rotation_xyzw[2];
  const float w = trs.rotation_xyzw[3];
  const float xx = x * x, yy = y * y, zz = z * z;
  const float xy = x * y, xz = x * z, yz = y * z;
  const float wx = w * x, wy = w * y, wz = w * z;

  const float sx = trs.scale[0], sy = trs.scale[1], sz = trs.scale[2];
  return {
      (1.0f - 2.0f * (yy + zz)) * sx, 2.0f * (xy + wz) * sx,          2.0f * (xz - wy) * sx,          0.0f,
      2.0f * (xy - wz) * sy,          (1.0f - 2.0f * (xx + zz)) * sy, 2.0f * (yz + wx) * sy,          0.0f,
      2.0f * (xz + wy) * sz,          2.0f * (yz - wx) * sz,          (1.0f - 2.0f * (xx + yy)) * sz, 0.0f,
      trs.translation[0],             trs.translation[1],             trs.translation[2],             1.0f,
  };
}

std::array<float, 16> mul_mat4(const std::array<float, 16>& a,
                               const std::array<float, 16>& b) noexcept {
  std::array<float, 16> r{};
  for (int col = 0; col < 4; ++col) {
    for (int row = 0; row < 4; ++row) {
      float sum = 0.0f;
      for (int k = 0; k < 4; ++k) {
        sum += a[k * 4 + row] * b[col * 4 + k];
      }
      r[col * 4 + row] = sum;
    }
  }
  return r;
}

}  // namespace

void evaluate_anim_clip(const PokoAnimClip& clip,
                        std::uint32_t prev_tick_q16,
                        std::uint32_t tick_q16,
                        std::vector<AnimTransform>& out_local_poses,
                        std::vector<std::string>& out_fired_events) {
  out_fired_events.clear();
  out_local_poses.assign(clip.joint_count, AnimTransform{});
  if (clip.joint_count == 0) return;

  std::uint32_t sample_t = tick_q16;
  std::uint32_t prev_t = prev_tick_q16;
  if (clip.duration_q16 > 0) {
    sample_t = clip.loop ? (tick_q16 % clip.duration_q16)
                         : std::min(tick_q16, clip.duration_q16);
    prev_t = clip.loop ? (prev_tick_q16 % clip.duration_q16)
                       : std::min(prev_tick_q16, clip.duration_q16);
  }

  for (std::uint16_t j = 0; j < clip.joint_count; ++j) {
    const AnimKeyframe* prev_k = nullptr;
    const AnimKeyframe* next_k = nullptr;
    for (const auto& kf : clip.keyframes) {
      if (kf.joint_index != j) continue;
      if (kf.tick_q16 <= sample_t) prev_k = &kf;
      if (kf.tick_q16 >= sample_t && !next_k) {
        next_k = &kf;
        break;
      }
    }
    if (prev_k && next_k && next_k->tick_q16 > prev_k->tick_q16) {
      const float alpha = static_cast<float>(sample_t - prev_k->tick_q16) /
                          static_cast<float>(next_k->tick_q16 - prev_k->tick_q16);
      out_local_poses[j] = lerp_transform(prev_k->local, next_k->local, alpha);
    } else if (prev_k) {
      out_local_poses[j] = prev_k->local;
    } else if (next_k) {
      out_local_poses[j] = next_k->local;
    }
  }

  const bool wrapped = clip.loop && clip.duration_q16 > 0 && sample_t < prev_t;
  for (const auto& m : clip.markers) {
    const std::uint32_t mt =
        clip.duration_q16 > 0 && clip.loop ? (m.tick_q16 % clip.duration_q16) : m.tick_q16;
    if (!wrapped) {
      if (mt > prev_t && mt <= sample_t) out_fired_events.push_back(m.name);
    } else {
      if (mt > prev_t || mt <= sample_t) out_fired_events.push_back(m.name);
    }
  }
}

void blend_poses(std::span<const AnimTransform> a,
                 std::span<const AnimTransform> b,
                 float alpha,
                 std::vector<AnimTransform>& out) {
  const float t = std::clamp(alpha, 0.0f, 1.0f);
  const std::size_t n = std::min(a.size(), b.size());
  out.resize(n);
  for (std::size_t i = 0; i < n; ++i) {
    out[i] = lerp_transform(a[i], b[i], t);
  }
}

void build_skin_palette(std::span<const SkeletonJoint> skeleton,
                        std::span<const AnimTransform> local_poses,
                        std::vector<std::array<float, 16>>& out_matrices) {
  const std::size_t n = skeleton.size();
  out_matrices.resize(n);
  std::vector<std::array<float, 16>> world_mats(n);

  for (std::size_t i = 0; i < n; ++i) {
    const AnimTransform& local = i < local_poses.size() ? local_poses[i] : skeleton[i].bind_local;
    const auto local_m = trs_to_mat4(local);
    const std::int16_t parent = skeleton[i].parent;
    if (parent >= 0 && static_cast<std::size_t>(parent) < i) {
      world_mats[i] = mul_mat4(world_mats[static_cast<std::size_t>(parent)], local_m);
    } else {
      world_mats[i] = local_m;
    }
    out_matrices[i] = mul_mat4(world_mats[i], skeleton[i].inverse_bind_matrix);
  }
}

std::uint32_t AnimStateMachine::add_state(PokoAnimClip clip) {
  const auto id = static_cast<std::uint32_t>(states_.size());
  states_.push_back(std::move(clip));
  return id;
}

void AnimStateMachine::add_transition(AnimTransitionRule rule) {
  transitions_.push_back(std::move(rule));
}

void AnimStateMachine::set_bool(std::string_view name, bool v) {
  bool_params_[std::string(name)] = v;
}

void AnimStateMachine::set_float(std::string_view name, float v) {
  float_params_[std::string(name)] = v;
}

void AnimStateMachine::set_int(std::string_view name, std::int32_t v) {
  int_params_[std::string(name)] = v;
}

bool AnimStateMachine::condition_met(const AnimTransitionRule& r) const {
  switch (r.op) {
    case AnimParamOp::bool_true: {
      const auto it = bool_params_.find(r.param_name);
      return it != bool_params_.end() && it->second;
    }
    case AnimParamOp::bool_false: {
      const auto it = bool_params_.find(r.param_name);
      return it == bool_params_.end() || !it->second;
    }
    case AnimParamOp::float_greater: {
      const auto it = float_params_.find(r.param_name);
      return it != float_params_.end() && it->second > r.float_threshold;
    }
    case AnimParamOp::float_less: {
      const auto it = float_params_.find(r.param_name);
      return it != float_params_.end() && it->second < r.float_threshold;
    }
    case AnimParamOp::int_equal: {
      const auto it = int_params_.find(r.param_name);
      return it != int_params_.end() && it->second == r.int_value;
    }
  }
  return false;
}

void AnimStateMachine::step(std::uint32_t dt_q16,
                            std::vector<AnimTransform>& out_poses,
                            std::vector<std::string>& out_events) {
  out_events.clear();
  if (states_.empty()) return;

  // Check transitions from current state in deterministic registration order.
  for (const auto& tr : transitions_) {
    if (tr.from_state == current_state_ && tr.to_state < states_.size() && condition_met(tr)) {
      if (tr.blend_duration_q16 > 0) {
        blending_ = true;
        prev_state_ = current_state_;
        prev_tick_q16_ = current_tick_q16_;
        blend_elapsed_q16_ = 0;
        blend_total_q16_ = tr.blend_duration_q16;
      } else {
        blending_ = false;
      }
      current_state_ = tr.to_state;
      current_tick_q16_ = 0;
      break;
    }
  }

  const std::uint32_t old_t = current_tick_q16_;
  current_tick_q16_ += dt_q16;
  evaluate_anim_clip(states_[current_state_], old_t, current_tick_q16_, out_poses, out_events);

  if (blending_) {
    const std::uint32_t old_prev_t = prev_tick_q16_;
    prev_tick_q16_ += dt_q16;
    blend_elapsed_q16_ += dt_q16;

    std::vector<AnimTransform> prev_poses;
    std::vector<std::string> ignored_events;
    evaluate_anim_clip(states_[prev_state_], old_prev_t, prev_tick_q16_, prev_poses, ignored_events);

    const float alpha = std::clamp(
        static_cast<float>(blend_elapsed_q16_) / static_cast<float>(blend_total_q16_),
        0.0f, 1.0f);
    std::vector<AnimTransform> blended;
    blend_poses(prev_poses, out_poses, alpha, blended);
    out_poses = std::move(blended);

    if (blend_elapsed_q16_ >= blend_total_q16_) {
      blending_ = false;
    }
  }
}

}  // namespace poko::scene
