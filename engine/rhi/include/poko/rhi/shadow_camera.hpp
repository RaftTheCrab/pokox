#pragma once
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace poko::rhi {
// R4: directional shadow map camera. Builds a right-handed look-at from
// eye = center + direction * 2r to center with an orthographic projection that
// maps view depth [near, far] onto clip z [0, 1] (Diligent/Vulkan range).
// Output is column-major for GLSL `light_view_proj * model * vec4(pos, 1)`.
inline constexpr std::uint32_t kShadowMapSize = 1024;

inline bool compute_shadow_camera(float dx, float dy, float dz, float cx, float cy, float cz,
                                  float radius, std::array<float, 16>& out) noexcept {
  if (!std::isfinite(dx) || !std::isfinite(dy) || !std::isfinite(dz)) return false;
  if (!std::isfinite(cx) || !std::isfinite(cy) || !std::isfinite(cz)) return false;
  if (!std::isfinite(radius) || radius <= 0.0f) return false;
  const double lx = dx, ly = dy, lz = dz;
  const double length = std::sqrt(lx * lx + ly * ly + lz * lz);
  if (!(length > 1e-9)) return false;
  const double fx = -lx / length, fy = -ly / length, fz = -lz / length;
  double ux = 0.0, uy = 1.0, uz = 0.0;
  if (std::fabs(fy) > 0.99) {
    ux = 0.0;
    uy = 0.0;
    uz = 1.0;
  }
  double rx = fy * uz - fz * uy;
  double ry = fz * ux - fx * uz;
  double rz = fx * uy - fy * ux;
  const double rl = std::sqrt(rx * rx + ry * ry + rz * rz);
  if (!(rl > 1e-9)) return false;
  rx /= rl;
  ry /= rl;
  rz /= rl;
  const double tx = ry * fz - rz * fy;
  const double ty = rz * fx - rx * fz;
  const double tz = rx * fy - ry * fx;
  const double r = radius;
  const double ex = cx + (lx / length) * 2.0 * r;
  const double ey = cy + (ly / length) * 2.0 * r;
  const double ez = cz + (lz / length) * 2.0 * r;
  const double h = r * 1.05;
  const double near = r * 0.5, far = r * 3.5;
  const double sx = 1.0 / h, sy = 1.0 / h;
  const double a = -1.0 / (far - near), b = -near / (far - near);
  const double r3 = -(rx * ex + ry * ey + rz * ez);
  const double u3 = -(tx * ex + ty * ey + tz * ez);
  const double f3 = (fx * ex + fy * ey + fz * ez);
  out = {static_cast<float>(sx * rx), static_cast<float>(sy * tx), static_cast<float>(a * -fx), 0.0f,
         static_cast<float>(sx * ry), static_cast<float>(sy * ty), static_cast<float>(a * -fy), 0.0f,
         static_cast<float>(sx * rz), static_cast<float>(sy * tz), static_cast<float>(a * -fz), 0.0f,
         static_cast<float>(sx * r3), static_cast<float>(sy * u3), static_cast<float>(a * f3 + b), 1.0f};
  for (float value : out)
    if (!std::isfinite(value)) return false;
  return true;
}
}  // namespace poko::rhi
