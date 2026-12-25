#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace poko::render {

// Spec 23 / Track 5: Instanced PBR mesh batching, 4-LOD selection, VP frustum
// extraction/culling, and transparent back-to-front depth sorting.

enum class MaterialTemplate : std::uint8_t {
  pbr_opaque = 0,
  unlit = 1,
  cutout = 2,
  emissive = 3,
  transparent = 4,  // rendered last, sorted back-to-front
};

struct PbrMaterialParams {
  MaterialTemplate tmpl = MaterialTemplate::pbr_opaque;
  std::array<float, 4> base_color{1.0f, 1.0f, 1.0f, 1.0f};
  float metallic = 0.0f;
  float roughness = 0.5f;
  float alpha_cutoff = 0.5f;
  float emissive_strength = 0.0f;
};

struct RenderMeshItem {
  std::uint32_t mesh_id = 0;
  std::uint32_t material_id = 0;
  MaterialTemplate tmpl = MaterialTemplate::pbr_opaque;
  std::array<float, 3> center{0.0f, 0.0f, 0.0f};
  float bounding_radius = 1.0f;
  std::array<std::uint32_t, 4> lod_mesh_ids{0, 0, 0, 0};  // optional LOD0..LOD3 overrides
  bool has_lods = false;
  std::array<float, 16> model_matrix{
      1, 0, 0, 0,
      0, 1, 0, 0,
      0, 0, 1, 0,
      0, 0, 0, 1};
};

struct FrustumPlane {
  std::array<float, 4> abcd{0.0f, 0.0f, 1.0f, 0.0f};  // ax + by + cz + d >= 0 inside
};

struct InstancedMeshBatch {
  std::uint32_t mesh_id = 0;
  std::uint32_t material_id = 0;
  MaterialTemplate tmpl = MaterialTemplate::pbr_opaque;
  std::uint32_t instance_offset = 0;
  std::uint32_t instance_count = 0;
};

struct MeshBatchConfig {
  std::array<float, 3> camera_position{0.0f, 0.0f, 0.0f};
  std::array<float, 3> lod_distances{15.0f, 40.0f, 90.0f};
};

struct MeshBatchOutput {
  std::vector<std::array<float, 16>> instance_matrices;
  std::vector<InstancedMeshBatch> batches;
  std::size_t culled_count = 0;
};

// Extracts 6 normalized frustum planes (L, R, B, T, N, F) from a column-major 4x4 VP matrix.
[[nodiscard]] std::array<FrustumPlane, 6> extract_frustum_planes(
    const std::array<float, 16>& vp_col_major) noexcept;

// Sphere-vs-frustum test against normalized planes (ax + by + cz + d >= 0
// inside): true when the sphere at `center` with `radius` touches the frustum.
[[nodiscard]] bool sphere_in_frustum(const std::array<float, 3>& center,
                                     float radius,
                                     std::span<const FrustumPlane> planes) noexcept;

// Selects LOD index [0..3] from camera distance against ascending thresholds.
[[nodiscard]] std::uint8_t select_lod(
    float distance, const std::array<float, 3>& thresholds) noexcept;

// Culls `items` against `frustum` (empty span disables culling), selects LODs,
// sorts opaque/cutout/emissive by state and transparent back-to-front, and emits
// instanced draw batches.
void build_instanced_mesh_batches(std::span<const RenderMeshItem> items,
                                  std::span<const FrustumPlane> frustum,
                                  MeshBatchOutput& out,
                                  const MeshBatchConfig& config = {});

}  // namespace poko::render
