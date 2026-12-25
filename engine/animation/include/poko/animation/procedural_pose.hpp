#pragma once

#include <cmath>
#include <cstdint>

namespace poko::animation {

// R7: v1 minimal character rig (docs/plan/18 §3) — presentation-only
// procedural Idle / Walk / Celebrate pose offsets driven by entity speed.
// Never touches the fixed-point simulation or the server physics capsule.
enum class ProceduralState : std::uint8_t { idle, walk, celebrate };

struct ProceduralPose {
  float bob_meters = 0.0f;    // vertical offset added to the render translation
  float yaw_sway = 0.0f;      // small yaw oscillation around the facing angle
};

struct ProceduralPoseConfig {
  float walk_threshold_mps = 0.15f;
  float walk_speed_mps = 6.0f;   // speed at which the cycle reaches full stride
  float bob_amplitude = 0.05f;   // metres at full stride
  float sway_radians = 0.04f;    // yaw sway at full stride
  float step_hz = 2.2f;          // full walk cycles per second
  float celebrate_hop = 0.18f;   // metres on a celebrate hop
};

[[nodiscard]] inline ProceduralState select_procedural_state(float speed_mps,
                                                             bool celebrate) noexcept {
  if (celebrate) return ProceduralState::celebrate;
  return speed_mps > 0.15f ? ProceduralState::walk : ProceduralState::idle;
}

// time_seconds drives the cycle phase; speed_scale in [0, 1] is stride blend.
[[nodiscard]] inline ProceduralPose evaluate_procedural_pose(
    ProceduralState state,
    float speed_mps,
    double time_seconds,
    ProceduralPoseConfig config = {}) noexcept {
  constexpr double kTwoPi = 6.28318530717958647692;
  ProceduralPose pose{};
  switch (state) {
    case ProceduralState::idle: {
      // Slow breathing bob so a standing player is not frozen.
      const float breath = static_cast<float>(std::sin(time_seconds * kTwoPi * 0.25));
      pose.bob_meters = config.bob_amplitude * 0.2f * breath;
      return pose;
    }
    case ProceduralState::walk: {
      const float blend = config.walk_speed_mps > 0.0f
                              ? std::fmin(std::fmax(speed_mps / config.walk_speed_mps, 0.0f), 1.0f)
                              : 1.0f;
      const double phase = time_seconds * kTwoPi * config.step_hz;
      pose.bob_meters = config.bob_amplitude * blend * static_cast<float>(std::fabs(std::sin(phase)));
      pose.yaw_sway = config.sway_radians * blend * static_cast<float>(std::sin(phase));
      return pose;
    }
    case ProceduralState::celebrate: {
      const double phase = time_seconds * kTwoPi * 1.5;
      pose.bob_meters = config.celebrate_hop * static_cast<float>(std::fabs(std::sin(phase)));
      pose.yaw_sway = config.sway_radians * 2.0f * static_cast<float>(std::sin(phase * 0.5));
      return pose;
    }
  }
  return pose;
}

}  // namespace poko::animation
