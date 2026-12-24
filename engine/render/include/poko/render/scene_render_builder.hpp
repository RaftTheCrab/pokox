#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "poko/render/mesh_batcher.hpp"
#include "poko/scene/runtime.hpp"

namespace poko::render {

// P4 D4: the fixed-point-to-float boundary between the deterministic scene and
// the renderer. The conversion lives here and only here — presentation
// isolation (spec 32:55): nothing that feeds a determinism hash touches this
// code, and nothing in poko_scene converts to float.

// WorldTransform as a column-major mat4 (GLSL std140 layout, Vulkan [0,1]
// depth conventions downstream). Model = T * R * diag(scale): world_pos =
// R * (scale * v) + translation, matching scene::transform_point semantics.
// Q16.16 raw values convert exactly (raw / 65536); the scale multiplies after
// conversion, so a uniform-scale identity rotation is exactly diagonal.
[[nodiscard]] std::array<float, 16> mat4_from_world(
    const scene::WorldTransform& transform) noexcept;

// One uploaded mesh: the dense mesh_id the batcher and pass reference, and the
// AssetTable key whose PMES the pass must upload for it.
struct SceneMeshUpload {
  std::uint32_t mesh_id = 0;
  std::string asset_key;
};

// The per-frame output: what to upload (distinct asset keys, first-seen order)
// and what to batch (one item per mesh entity, dense-index order).
struct SceneRenderBuild {
  std::vector<SceneMeshUpload> uploads;
  std::vector<RenderMeshItem> items;
};

// Optional per-key bounding radius of the unit-scale mesh. The renderer has no
// mesh metadata without loading the PMES, so a consumer that has loaded the
// meshes supplies real radii; absent entries assume a unit-bounding-radius
// mesh.
using MeshBoundsLookup =
    std::function<std::optional<float>(std::string_view asset_key)>;

// Walks the world's mesh entities in dense-index order and emits RenderMeshItems:
// mesh_id from the upload list, center at the world translation, bounding
// radius = mesh radius (or 1.0 when unknown) times the largest scale component,
// and the float model matrix from mat4_from_world. A mesh handle whose key is
// no longer live is skipped (the batcher never sees it). Pure function over the
// fixed-point world; may allocate.
[[nodiscard]] SceneRenderBuild build_scene_render_items(
    const scene::World& world, const scene::AssetTable& assets,
    const MeshBoundsLookup& bounds = {});

}  // namespace poko::render
