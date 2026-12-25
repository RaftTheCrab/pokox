#pragma once
#include <array>

namespace poko::rhi {
// R1: converts a column-major clip matrix from the Vulkan/Diligent [0, 1]
// depth convention (OrbitCamera::view_proj, compute_shadow_camera) to the
// OpenGL ES [-1, 1] NDC depth convention: z_gl = 2 * z_vk - w. The x, y and
// w rows are unchanged, so the same camera and shadow matrices feed both
// backends without duplicating projection math.
[[nodiscard]] inline std::array<float, 16> vulkan_clip_to_gl_depth(
    const std::array<float, 16>& in) noexcept {
  std::array<float, 16> out = in;
  out[2] = 2.0f * in[2] - in[3];
  out[6] = 2.0f * in[6] - in[7];
  out[10] = 2.0f * in[10] - in[11];
  out[14] = 2.0f * in[14] - in[15];
  return out;
}
}  // namespace poko::rhi
