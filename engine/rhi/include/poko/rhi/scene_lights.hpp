#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <span>

namespace poko::rhi {
// R4: uniform light set of up to four directional lights plus an ambient term
// for the scene pass. The GPU payload is nine std140 vec4s:
//   [0..3]   ambient rgb, w = active light count
//   [4..19]  light_dirs[i]   = direction toward the light (normalized), w = 0
//   [20..35] light_colors[i] = colour * intensity, w = 0
// Defaults reproduce the legacy single-light look (ambient 0.25 + one white
// light in the previous hardcoded direction).
inline constexpr std::size_t kMaxSceneLights = 4;
inline constexpr std::size_t kSceneLightSetFloats = 36;
inline constexpr float kDefaultSceneAmbient = 0.25f;

struct SceneLight {
  std::array<float, 3> direction{0.39801488f, 0.69652603f, 0.5970223f};
  std::array<float, 3> color{1.0f, 1.0f, 1.0f};
  float intensity = 1.0f;
};

class SceneLightSet final {
 public:
  SceneLightSet() noexcept = default;

  // Replaces the whole set. Rejects an empty or oversized list, non-finite
  // values, zero-length directions, negative colours and negative intensities
  // (ambient only must be finite and >= 0) without changing the previous set.
  [[nodiscard]] bool set(std::span<const SceneLight> lights, float ambient) noexcept {
    if (lights.empty() || lights.size() > kMaxSceneLights) return false;
    if (!std::isfinite(ambient) || ambient < 0.0f) return false;
    std::array<SceneLight, kMaxSceneLights> normalized{};
    for (std::size_t i = 0; i < lights.size(); ++i) {
      const SceneLight& in = lights[i];
      const double length = std::hypot(static_cast<double>(in.direction[0]),
                                       static_cast<double>(in.direction[1]),
                                       static_cast<double>(in.direction[2]));
      if (!std::isfinite(length) || length == 0.0) return false;
      if (!std::isfinite(in.intensity) || in.intensity < 0.0f) return false;
      for (float c : in.color)
        if (!std::isfinite(c) || c < 0.0f) return false;
      for (int axis = 0; axis < 3; ++axis) {
        const float value = static_cast<float>(in.direction[axis] / length);
        if (!std::isfinite(value)) return false;
        normalized[i].direction[axis] = value;
      }
      normalized[i].color = in.color;
      normalized[i].intensity = in.intensity;
    }
    lights_ = normalized;
    count_ = lights.size();
    ambient_ = ambient;
    return true;
  }

  // Changes the direction of one active light (legacy single-light path).
  [[nodiscard]] bool set_direction(std::size_t index, float x, float y, float z) noexcept {
    if (index >= count_) return false;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(z)) return false;
    const double length = std::hypot(static_cast<double>(x), static_cast<double>(y), static_cast<double>(z));
    if (length == 0.0 || !std::isfinite(length)) return false;
    const float nx = static_cast<float>(x / length);
    const float ny = static_cast<float>(y / length);
    const float nz = static_cast<float>(z / length);
    if (!std::isfinite(nx) || !std::isfinite(ny) || !std::isfinite(nz)) return false;
    lights_[index].direction = {nx, ny, nz};
    return true;
  }

  [[nodiscard]] std::size_t count() const noexcept { return count_; }
  [[nodiscard]] float ambient() const noexcept { return ambient_; }
  [[nodiscard]] const SceneLight& light(std::size_t index) const noexcept { return lights_[index]; }

  [[nodiscard]] std::array<float, kSceneLightSetFloats> data() const noexcept {
    std::array<float, kSceneLightSetFloats> out{};
    out[0] = ambient_;
    out[3] = static_cast<float>(count_);
    for (std::size_t i = 0; i < count_; ++i) {
      const std::size_t dir = 4 + i * 4;
      const std::size_t col = 20 + i * 4;
      for (int axis = 0; axis < 3; ++axis) {
        out[dir + axis] = lights_[i].direction[axis];
        out[col + axis] = lights_[i].color[axis] * lights_[i].intensity;
      }
    }
    return out;
  }

 private:
  float ambient_ = kDefaultSceneAmbient;
  std::size_t count_ = 1;
  std::array<SceneLight, kMaxSceneLights> lights_{};
};
}  // namespace poko::rhi
