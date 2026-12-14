#include "poko/render/mesh_batcher.hpp"

#include <algorithm>
#include <cmath>
#include <tuple>

namespace poko::render {
namespace {

FrustumPlane normalize_plane(float a, float b, float c, float d) noexcept {
  const float len = std::sqrt(a * a + b * b + c * c);
  if (len <= 1e-8f) return FrustumPlane{{0.0f, 0.0f, 1.0f, 0.0f}};
  const float inv = 1.0f / len;
  return FrustumPlane{{a * inv, b * inv, c * inv, d * inv}};
}

bool sphere_in_frustum(const std::array<float, 3>& c,
                       float r,
                       std::span<const FrustumPlane> planes) noexcept {
  for (const auto& p : planes) {
    const float dist = p.abcd[0] * c[0] + p.abcd[1] * c[1] + p.abcd[2] * c[2] + p.abcd[3];
    if (dist < -r) return false;
  }
  return true;
}

float dist_sq(const std::array<float, 3>& a, const std::array<float, 3>& b) noexcept {
  const float dx = a[0] - b[0];
  const float dy = a[1] - b[1];
  const float dz = a[2] - b[2];
  return dx * dx + dy * dy + dz * dz;
}

}  // namespace

std::array<FrustumPlane, 6> extract_frustum_planes(
    const std::array<float, 16>& m) noexcept {
  // Column-major matrix m[col*4 + row]: row r is (m[r], m[4+r], m[8+r], m[12+r]).
  const auto row = [&](int r, int c) noexcept { return m[c * 4 + r]; };
  return {
      normalize_plane(row(3, 0) + row(0, 0), row(3, 1) + row(0, 1), row(3, 2) + row(0, 2), row(3, 3) + row(0, 3)), // Left
      normalize_plane(row(3, 0) - row(0, 0), row(3, 1) - row(0, 1), row(3, 2) - row(0, 2), row(3, 3) - row(0, 3)), // Right
      normalize_plane(row(3, 0) + row(1, 0), row(3, 1) + row(1, 1), row(3, 2) + row(1, 2), row(3, 3) + row(1, 3)), // Bottom
      normalize_plane(row(3, 0) - row(1, 0), row(3, 1) - row(1, 1), row(3, 2) - row(1, 2), row(3, 3) - row(1, 3)), // Top
      normalize_plane(row(3, 0) + row(2, 0), row(3, 1) + row(2, 1), row(3, 2) + row(2, 2), row(3, 3) + row(2, 3)), // Near
      normalize_plane(row(3, 0) - row(2, 0), row(3, 1) - row(2, 1), row(3, 2) - row(2, 2), row(3, 3) - row(2, 3)), // Far
  };
}

std::uint8_t select_lod(float distance, const std::array<float, 3>& thresholds) noexcept {
  if (distance < thresholds[0]) return 0;
  if (distance < thresholds[1]) return 1;
  if (distance < thresholds[2]) return 2;
  return 3;
}

void build_instanced_mesh_batches(std::span<const RenderMeshItem> items,
                                  std::span<const FrustumPlane> frustum,
                                  MeshBatchOutput& out,
                                  const MeshBatchConfig& config) {
  out.instance_matrices.clear();
  out.batches.clear();
  out.culled_count = 0;

  struct VisibleEntry {
    const RenderMeshItem* item = nullptr;
    std::uint32_t effective_mesh_id = 0;
    float cam_dist_sq = 0.0f;
  };

  std::vector<VisibleEntry> visible;
  visible.reserve(items.size());

  for (const auto& item : items) {
    if (!frustum.empty() && !sphere_in_frustum(item.center, item.bounding_radius, frustum)) {
      ++out.culled_count;
      continue;
    }
    const float d2 = dist_sq(item.center, config.camera_position);
    std::uint32_t mesh_id = item.mesh_id;
    if (item.has_lods) {
      const std::uint8_t lod = select_lod(std::sqrt(d2), config.lod_distances);
      const std::uint32_t lod_id = static_cast<std::uint32_t>(item.lod_mesh_ids[lod]);
      if (lod_id != 0) mesh_id = lod_id;
    }
    visible.push_back(VisibleEntry{&item, mesh_id, d2});
  }

  std::stable_sort(visible.begin(), visible.end(),
                   [](const VisibleEntry& a, const VisibleEntry& b) {
                     const bool a_trans = a.item->tmpl == MaterialTemplate::transparent;
                     const bool b_trans = b.item->tmpl == MaterialTemplate::transparent;
                     if (a_trans != b_trans) return !a_trans;  // opaque passes before transparent
                     if (a_trans) {
                       // Transparent: back-to-front by distance descending.
                       if (a.cam_dist_sq != b.cam_dist_sq) return a.cam_dist_sq > b.cam_dist_sq;
                       return std::tie(a.item->material_id, a.effective_mesh_id) <
                              std::tie(b.item->material_id, b.effective_mesh_id);
                     }
                     return std::tie(a.item->tmpl, a.item->material_id, a.effective_mesh_id) <
                            std::tie(b.item->tmpl, b.item->material_id, b.effective_mesh_id);
                   });

  out.instance_matrices.reserve(visible.size());
  for (const VisibleEntry& entry : visible) {
    const std::uint32_t offset = static_cast<std::uint32_t>(out.instance_matrices.size());
    out.instance_matrices.push_back(entry.item->model_matrix);

    if (!out.batches.empty()) {
      auto& back = out.batches.back();
      if (back.tmpl == entry.item->tmpl && back.material_id == entry.item->material_id &&
          back.mesh_id == entry.effective_mesh_id) {
        ++back.instance_count;
        continue;
      }
    }
    out.batches.push_back(InstancedMeshBatch{
        entry.effective_mesh_id,
        entry.item->material_id,
        entry.item->tmpl,
        offset,
        1,
    });
  }
}

}  // namespace poko::render
