#include "poko/render/mesh_batcher.hpp"
#include "poko/render/remote_pose_interpolator.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)
}  // namespace

int main() {
  using namespace poko::render;

  // Single frustum plane: z >= 0
  std::vector<FrustumPlane> planes = {{{0.0f, 0.0f, 1.0f, 0.0f}}};

  std::vector<RenderMeshItem> items = {
      {.mesh_id = 10, .material_id = 2, .tmpl = MaterialTemplate::pbr_opaque, .center = {0, 0, 5}, .bounding_radius = 1.0f},
      {.mesh_id = 10, .material_id = 2, .tmpl = MaterialTemplate::pbr_opaque, .center = {2, 0, 5}, .bounding_radius = 1.0f},
      {.mesh_id = 20, .material_id = 5, .tmpl = MaterialTemplate::transparent, .center = {0, 0, 8}, .bounding_radius = 1.0f},
      {.mesh_id = 10, .material_id = 2, .tmpl = MaterialTemplate::pbr_opaque, .center = {0, 0, -10}, .bounding_radius = 1.0f}, // culled
  };

  MeshBatchOutput out;
  build_instanced_mesh_batches(items, planes, out);
  CHECK(out.culled_count == 1);
  CHECK(out.instance_matrices.size() == 3);
  CHECK(out.batches.size() == 2);
  CHECK(out.batches[0].instance_count == 2);
  CHECK(out.batches[1].instance_count == 1);

  // Verify VP frustum extraction (identity VP = [-1, 1]^3 NDC cube), LODs, and back-to-front transparent sort.
  const std::array<float, 16> ident = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1};
  const auto vp_planes = extract_frustum_planes(ident);
  CHECK(select_lod(5.0f, {15.0f, 40.0f, 90.0f}) == 0);
  CHECK(select_lod(50.0f, {15.0f, 40.0f, 90.0f}) == 2);

  std::vector<RenderMeshItem> sorted_items = {
      {.mesh_id = 1, .material_id = 1, .tmpl = MaterialTemplate::transparent, .center = {0, 0, 0.1f}, .bounding_radius = 0.1f},
      {.mesh_id = 2, .material_id = 2, .tmpl = MaterialTemplate::transparent, .center = {0, 0, 0.8f}, .bounding_radius = 0.1f},
      {.mesh_id = 3, .material_id = 1, .tmpl = MaterialTemplate::pbr_opaque, .center = {0, 0, 0.5f}, .bounding_radius = 0.1f, .lod_mesh_ids = {100, 101, 102, 103}, .has_lods = true},
      {.mesh_id = 4, .material_id = 1, .tmpl = MaterialTemplate::pbr_opaque, .center = {5, 0, 0.0f}, .bounding_radius = 0.1f}, // outside identity frustum
  };
  MeshBatchConfig cfg;
  cfg.camera_position = {0, 0, 0};
  cfg.lod_distances = {0.2f, 1.0f, 2.0f};
  build_instanced_mesh_batches(sorted_items, vp_planes, out, cfg);
  CHECK(out.culled_count == 1);
  CHECK(out.batches.size() == 3);
  CHECK(out.batches[0].tmpl == MaterialTemplate::pbr_opaque && out.batches[0].mesh_id == 101); // LOD1 selected
  CHECK(out.batches[1].mesh_id == 2); // further transparent (z=0.8) drawn before nearer (z=0.1)
  CHECK(out.batches[2].mesh_id == 1);

  // R3: public sphere-vs-frustum test agrees with the batcher's culling planes.
  {
    CHECK(sphere_in_frustum({0.0f, 0.0f, 0.0f}, 0.1f, vp_planes));
    CHECK(sphere_in_frustum({1.05f, 0.0f, 0.0f}, 0.1f, vp_planes));  // touching the +x face
    CHECK(!sphere_in_frustum({1.2f, 0.0f, 0.0f}, 0.1f, vp_planes));  // clear gap outside
    CHECK(!sphere_in_frustum({0.0f, 0.0f, -1.2f}, 0.1f, vp_planes));
  }

  // R6: remote snapshot interpolator buffers 30 Hz poses and samples smoothly.
  {
    using poko::render::RemotePose;
    using poko::render::RemotePoseInterpolator;
    RemotePoseInterpolator interp;
    std::vector<RemotePose> a{{0.0f, 0.0f, 0.0f}};
    std::vector<RemotePose> b{{30.0f, -10.0f, 0.0f}};
    CHECK(interp.buffered_snapshots() == 0);
    CHECK(interp.push(100, a));
    CHECK(!interp.push(100, b));  // duplicate tick ignored
    CHECK(interp.push(101, b));
    interp.advance(1.0 / 60.0);
    CHECK(std::abs(interp.sample(0).x - 0.0f) < 1e-4f);
    interp.advance(1.0 / 60.0);
    interp.advance(1.0 / 60.0);  // tick 100.5: halfway between snapshots
    CHECK(std::abs(interp.sample(0).x - 15.0f) < 1e-4f);
    CHECK(std::abs(interp.sample(0).z + 5.0f) < 1e-4f);
    interp.advance(10.0);  // underrun: extrapolate at most one tick
    CHECK(std::abs(interp.sample(0).x - 60.0f) < 1e-4f);
    interp.clear();
    CHECK(interp.buffered_snapshots() == 0);
  }

  return g_failures == 0 ? 0 : 1;
}
