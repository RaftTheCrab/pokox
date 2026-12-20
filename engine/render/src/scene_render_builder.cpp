#include "poko/render/scene_render_builder.hpp"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace poko::render {

// Q16.16 -> float. Fixed uses int32 raw; double division keeps full 16.16
// precision (a float mantissa cannot hold all 32 raw bits, but dividing in
// double and rounding once matches every Q16.16 value to well under an LSB of
// scene scale for the ranges rendering consumes).
namespace {
constexpr double kFixedScale = 65536.0;
}  // namespace

std::array<float, 16> mat4_from_world(const scene::WorldTransform& transform) noexcept {
  const auto to_float = [](math::Fixed value) noexcept {
    return static_cast<float>(static_cast<double>(value.raw()) / kFixedScale);
  };
  std::array<float, 16> m{};  // zero-filled; last column row 3 set below.
  const float scale[3] = {to_float(transform.scale.x), to_float(transform.scale.y),
                          to_float(transform.scale.z)};
  // Fixed3 is row-major with world = R * v; the mat4's row r, column c holds
  // R.m[r][c] * scale[c]. Column-major storage puts (r, c) at c * 4 + r.
  for (int r = 0; r < 3; ++r) {
    m[0 * 4 + r] = to_float(transform.rotation.m[r][0]) * scale[0];
    m[1 * 4 + r] = to_float(transform.rotation.m[r][1]) * scale[1];
    m[2 * 4 + r] = to_float(transform.rotation.m[r][2]) * scale[2];
  }
  m[3 * 4 + 0] = to_float(transform.translation.x);
  m[3 * 4 + 1] = to_float(transform.translation.y);
  m[3 * 4 + 2] = to_float(transform.translation.z);
  m[3 * 4 + 3] = 1.0f;
  return m;
}

SceneRenderBuild build_scene_render_items(const scene::World& world,
                                          const scene::AssetTable& assets,
                                          const MeshBoundsLookup& bounds) {
  SceneRenderBuild out;
  out.items.reserve(world.entity_count());
  std::unordered_map<std::string, std::uint32_t> mesh_ids;  // asset key -> dense id
  for (std::size_t i = 0; i < world.entity_count(); ++i) {
    const scene::EntityView& view = world.at(i);
    if (!view.mesh.valid()) continue;
    const std::string_view key = assets.key(view.mesh);
    if (key.empty()) continue;  // stale handle: not renderable this frame
    const auto [found, inserted] =
        mesh_ids.emplace(std::string(key), static_cast<std::uint32_t>(out.uploads.size()));
    if (inserted) out.uploads.push_back({found->second, std::string(key)});

    RenderMeshItem item;
    item.mesh_id = found->second;
    const scene::WorldTransform& world_transform = world.world_transform(i);
    item.model_matrix = mat4_from_world(world_transform);
    item.center = {item.model_matrix[12], item.model_matrix[13], item.model_matrix[14]};
    float unit_radius = 1.0f;
    if (bounds) {
      if (const auto loaded = bounds(key)) unit_radius = *loaded;
    }
    // The linear part is R * diag(scale) with R orthonormal, so each column's
    // Euclidean norm equals the corresponding scale magnitude; the largest is
    // a conservative culling radius for a unit-radius mesh.
    const auto column_norm = [&m = item.model_matrix](int c) noexcept {
      const std::array<float, 16>& values = m;
      const float x = values[c * 4 + 0], y = values[c * 4 + 1], z = values[c * 4 + 2];
      return std::sqrt(x * x + y * y + z * z);
    };
    item.bounding_radius =
        unit_radius * std::max({column_norm(0), column_norm(1), column_norm(2)});
    out.items.push_back(std::move(item));
  }
  return out;
}

}  // namespace poko::render
