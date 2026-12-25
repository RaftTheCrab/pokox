// P4 D4 logic tier: scene render builder pure functions — Q16.16->float mat4
// conversion against hand-computed values, AssetTable->upload-key mapping, and
// fixture world -> expected batch items. No GPU, no dependencies beyond
// poko_scene + poko_framegraph (runs in the dependency-free CI job).
#include "poko/render/scene_render_builder.hpp"
#include "poko/render/scene_texture.hpp"
#include "poko/render/v1_renderer.hpp"
#include "poko/rhi/scene_lights.hpp"
#include "poko/rhi/shadow_camera.hpp"
#include "poko/rhi/gl_clip.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <limits>
#include <span>
#include <string>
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

bool near(float a, float b, float epsilon = 1e-4f) {
  return std::fabs(a - b) <= epsilon;
}

bool near_matrix(const std::array<float, 16>& a, const std::array<float, 16>& b,
                 float epsilon = 1e-4f) {
  for (std::size_t i = 0; i < 16; ++i)
    if (!near(a[i], b[i], epsilon)) return false;
  return true;
}
}  // namespace

int main() {
  using namespace poko;
  using scene::WorldTransform;

  // --- mat4 conversion: identity is exact -----------------------------------
  const auto identity = render::mat4_from_world(WorldTransform{});
  const std::array<float, 16> expected_identity = {
      1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  CHECK(near_matrix(identity, expected_identity, 0.0f));

  // Translation lands in column 3, exactly (1.5 = 98304/65536).
  {
    WorldTransform t;
    t.translation = {math::Fixed::from_raw(98304), math::Fixed::from_raw(-147456),
                     math::Fixed::from_raw(204472)};
    const auto m = render::mat4_from_world(t);
    CHECK(near(m[12], 1.5f));
    CHECK(near(m[13], -2.25f));
    CHECK(near(m[14], 3.12f, 1e-5f));  // 204472/65536 = 3.119995..., rounds to 3.12f
    CHECK(m[15] == 1.0f);
  }

  // Scale 2 is exact on the diagonal; translation row untouched.
  {
    WorldTransform t;
    t.scale = {math::Fixed::from_raw(2 * 65536), math::Fixed::from_raw(2 * 65536),
               math::Fixed::from_raw(2 * 65536)};
    const auto m = render::mat4_from_world(t);
    CHECK(m[0] == 2.0f && m[5] == 2.0f && m[10] == 2.0f);
    CHECK(m[1] == 0.0f && m[4] == 0.0f && m[9] == 0.0f && m[3] == 0.0f);
  }

  // Yaw 90 degrees (hand-computed from the scene's yaw-first Euler order:
  // R = [[0,0,1],[0,1,0],[-1,0,0]], so x-hat maps to -z-hat).
  {
    WorldTransform t;
    t.translation = {math::Fixed::from_raw(2 * 65536), math::Fixed::zero(), math::Fixed::zero()};
    t.rotation = scene::Fixed3::from_euler({math::Fixed::from_raw(102944),  // ~1.5708
                                            math::Fixed::zero(), math::Fixed::zero()});
    const auto m = render::mat4_from_world(t);
    // Column 0 (R * scale * x-hat) = (0, 0, -1).
    CHECK(near(m[0], 0.0f, 1e-4f));
    CHECK(near(m[1], 0.0f, 1e-4f));
    CHECK(near(m[2], -1.0f, 1e-4f));
    // Orthogonality: column norms 1 and mutually perpendicular (det = +1).
    const auto dot_cols = [&m](int a, int b) {
      return m[a * 4 + 0] * m[b * 4 + 0] + m[a * 4 + 1] * m[b * 4 + 1] +
             m[a * 4 + 2] * m[b * 4 + 2];
    };
    CHECK(near(dot_cols(0, 0), 1.0f) && near(dot_cols(1, 1), 1.0f) &&
          near(dot_cols(2, 2), 1.0f));
    CHECK(near(dot_cols(0, 1), 0.0f) && near(dot_cols(0, 2), 0.0f) &&
          near(dot_cols(1, 2), 0.0f));
    const float det =
        m[0] * (m[5] * m[10] - m[6] * m[9]) - m[4] * (m[1] * m[10] - m[2] * m[9]) +
        m[8] * (m[1] * m[6] - m[2] * m[5]);
    CHECK(near(det, 1.0f, 1e-3f));
  }

  // General Euler rotation: orthogonality survives the Q16.16 -> float step,
  // and model * v matches the fixed-point transform_point to well under an LSB
  // of scene resolution.
  {
    WorldTransform t;
    const auto fixed_angle = [](double radians) {
      return math::Fixed::from_raw(static_cast<std::int32_t>(radians * 65536.0));
    };
    t.translation = {math::Fixed::from_raw(98304), math::Fixed::from_raw(-147456),
                     math::Fixed::from_raw(204472)};
    t.rotation = scene::Fixed3::from_euler({fixed_angle(0.7), fixed_angle(-0.4), fixed_angle(1.1)});
    t.scale = {math::Fixed::from_raw(2 * 65536), math::Fixed::from_raw(3 * 65536),
               math::Fixed::from_raw(131072)};
    const auto m = render::mat4_from_world(t);
    const auto dot_cols = [&m](int a, int b) {
      return m[a * 4 + 0] * m[b * 4 + 0] + m[a * 4 + 1] * m[b * 4 + 1] +
             m[a * 4 + 2] * m[b * 4 + 2];
    };
    const float sx = 2.0f, sy = 3.0f, sz = 2.0f;
    CHECK(near(dot_cols(0, 0), sx * sx, 1e-3f));
    CHECK(near(dot_cols(1, 1), sy * sy, 1e-3f));
    CHECK(near(dot_cols(2, 2), sz * sz, 1e-3f));
    CHECK(near(dot_cols(0, 1), 0.0f, 1e-3f));
    CHECK(near(dot_cols(0, 2), 0.0f, 1e-3f));
    CHECK(near(dot_cols(1, 2), 0.0f, 1e-3f));

    // model * v against the fixed-point ground truth. The model matrix applies
    // scale, so the fixed-point reference transforms the scaled point
    // (0.25*2, -0.75*3, 1.5*2) = (0.5, -2.25, 3.0).
    const math::FixedVec3 scaled_point{
        math::Fixed::from_raw(32768), math::Fixed::from_raw(-147456),
        math::Fixed::from_raw(196608)};
    const math::FixedVec3 exact = scene::transform_point(t.rotation, scaled_point);
    const float point[3] = {0.25f, -0.75f, 1.5f};
    for (int r = 0; r < 3; ++r) {
      const float transformed = m[0 * 4 + r] * point[0] + m[1 * 4 + r] * point[1] +
                                m[2 * 4 + r] * point[2] + m[3 * 4 + r];
      const float expected = static_cast<float>(static_cast<double>(exact[r].raw()) / 65536.0) +
                             static_cast<float>(static_cast<double>(t.translation[r].raw()) / 65536.0);
      CHECK(near(transformed, expected, 1e-3f));
    }
  }

  // --- AssetTable -> upload keys and batch items over a fixture world -------
  scene::AssetTable assets;
  scene::Document doc;
  doc.root = 1;
  scene::Entity ground;
  ground.id = 1;
  ground.transform = scene::Transform{};
  ground.transform->translation = {math::Fixed::from_raw(13107), math::Fixed::zero(),
                                   math::Fixed::zero()};  // (0.2, 0, 0)
  ground.mesh = "rock";
  scene::Entity child;
  child.id = 2;
  child.parent = 1;
  child.mesh = "tree";
  child.transform = scene::Transform{};
  child.transform->translation = {math::Fixed::zero(), math::Fixed::from_raw(32768),
                                  math::Fixed::zero()};  // local (0, 0.5, 0)
  scene::Entity light_only;
  light_only.id = 3;
  light_only.transform = scene::Transform{};
  light_only.transform->translation = {math::Fixed::zero(), math::Fixed::from_raw(-65536),
                                       math::Fixed::zero()};
  doc.entities = {ground, child, light_only};

  scene::BuiltWorld built = scene::World::build(doc, assets);
  CHECK(built.error == std::error_code{});

  // Bounds loaded with the meshes: rock radius 0.75, tree unknown (unit).
  render::SceneRenderBuild build = render::build_scene_render_items(
      built.world, assets,
      [](std::string_view key) -> std::optional<float> {
        if (key == "rock") return 0.75f;
        return std::nullopt;
      });
  CHECK(build.uploads.size() == 2);
  CHECK(build.uploads[0].mesh_id == 0 && build.uploads[0].asset_key == "rock");
  CHECK(build.uploads[1].mesh_id == 1 && build.uploads[1].asset_key == "tree");
  CHECK(build.items.size() == 2);  // the transform-only entity renders nothing

  // Rock: world translation (0.2,0,0), default unit scale, loaded radius 0.75.
  CHECK(build.items[0].mesh_id == 0);
  CHECK(near(build.items[0].center[0], 0.2f) && near(build.items[0].center[1], 0.0f));
  CHECK(near(build.items[0].bounding_radius, 0.75f));
  // Tree: parent translation (0.2,0,0) + local (0,0.5,0) = (0.2,0.5,0), unit radius.
  CHECK(build.items[1].mesh_id == 1);
  CHECK(near(build.items[1].center[0], 0.2f) && near(build.items[1].center[1], 0.5f));
  CHECK(near(build.items[1].bounding_radius, 1.0f));

  // Scale feeds the radius: a 2x rock is culled at twice the distance.
  scene::Document scaled_doc = doc;
  scaled_doc.entities[0].transform->scale =
      {math::Fixed::from_raw(2 * 65536), math::Fixed::from_raw(2 * 65536),
       math::Fixed::from_raw(2 * 65536)};
  scene::BuiltWorld scaled_world = scene::World::build(scaled_doc, assets);
  render::SceneRenderBuild scaled_build = render::build_scene_render_items(
      scaled_world.world, assets, [](std::string_view key) -> std::optional<float> {
        if (key == "rock") return 0.75f;
        return std::nullopt;
      });
  CHECK(scaled_build.items.size() == 2);
  CHECK(near(scaled_build.items[0].bounding_radius, 1.5f));
  // Child inherits parent scale (no-shear convention): 2x unit tree.
  CHECK(near(scaled_build.items[1].bounding_radius, 2.0f));

  // The items feed the batcher unchanged: identity VP keeps both in frustum,
  // two distinct meshes give two batches with the builders' model matrices.
  std::array<render::FrustumPlane, 6> planes =
      render::extract_frustum_planes(std::array<float, 16>{1, 0, 0, 0, 0, 1, 0, 0,
                                                           0, 0, 1, 0, 0, 0, 0, 1});
  render::MeshBatchOutput batched;
  render::build_instanced_mesh_batches(build.items, planes, batched);
  CHECK(batched.culled_count == 0);
  CHECK(batched.instance_matrices.size() == 2);
  CHECK(batched.batches.size() == 2);
  CHECK(batched.batches[0].mesh_id == 0 && batched.batches[0].instance_count == 1);
  CHECK(batched.batches[1].mesh_id == 1 && batched.batches[1].instance_count == 1);
  CHECK(near_matrix(batched.instance_matrices[0], build.items[0].model_matrix, 0.0f));
  CHECK(near_matrix(batched.instance_matrices[1], build.items[1].model_matrix, 0.0f));

  // Off-frustum culling still flows from the builder's center/radius pair.
  scene::Document distant = doc;
  distant.entities[0].transform->translation = {
      math::Fixed::from_raw(50 * 65536), math::Fixed::zero(), math::Fixed::zero()};
  scene::BuiltWorld distant_world = scene::World::build(distant, assets);
  render::SceneRenderBuild distant_build =
      render::build_scene_render_items(distant_world.world, assets);
  render::MeshBatchOutput distant_batched;
  render::build_instanced_mesh_batches(distant_build.items, planes, distant_batched);
  CHECK(distant_batched.culled_count >= 1);

  // R1: v1 renderer selection and device-loss fallback policy.
  {
    using namespace poko::render;
    CHECK(choose_v1_renderer(true, true) == V1RendererBackend::vulkan_scene);
    CHECK(choose_v1_renderer(true, false) == V1RendererBackend::vulkan_scene);
    CHECK(choose_v1_renderer(false, true) == V1RendererBackend::sdl_geometry);

    V1RendererSession session(V1RendererBackend::vulkan_scene, true);
    CHECK(session.backend() == V1RendererBackend::vulkan_scene);
    CHECK(session.apply(V1FrameResult::presented));
    CHECK(!session.apply(V1FrameResult::resized));
    CHECK(!session.apply(V1FrameResult::skipped));
    CHECK(session.backend() == V1RendererBackend::vulkan_scene);
    CHECK(!session.lost() && !session.fell_back());
    CHECK(!session.apply(V1FrameResult::device_lost));
    CHECK(session.backend() == V1RendererBackend::sdl_geometry);
    CHECK(session.lost() && session.fell_back());
    CHECK(session.apply(V1FrameResult::presented));

    V1RendererSession no_fallback(V1RendererBackend::vulkan_scene, false);
    CHECK(!no_fallback.apply(V1FrameResult::device_lost));
    CHECK(no_fallback.backend() == V1RendererBackend::vulkan_scene);
    CHECK(no_fallback.lost() && !no_fallback.fell_back());

    V1RendererSession sdl_only(V1RendererBackend::sdl_geometry, true);
    CHECK(sdl_only.apply(V1FrameResult::presented));
    CHECK(!sdl_only.fell_back());
  }

  // R2: transcoded KTX2/Basis texture -> VulkanScenePass texture description.
  {
    using namespace poko::render;
    using poko::resource::TranscodeTarget;
    poko::resource::TranscodedTexture tex;
    tex.width = 8;
    tex.height = 8;
    tex.target = TranscodeTarget::bc7_rgba;
    tex.is_srgb = true;
    tex.mips.push_back({8, 8, 32, std::vector<std::uint8_t>(64, 1)});
    tex.mips.push_back({4, 4, 16, std::vector<std::uint8_t>(16, 2)});
    const auto bc7 = scene_texture_from_transcoded(tex);
    CHECK(bc7.has_value());
    if (bc7.has_value()) {
      CHECK(bc7->format == poko::rhi::SceneTextureFormat::bc7_srgb);
      CHECK(bc7->mips.size() == 2);
      CHECK(bc7->mips[0].width == 8 && bc7->mips[0].height == 8);
      CHECK(bc7->mips[0].row_pitch_bytes == 32 && bc7->mips[0].size == 64);
      CHECK(bc7->mips[0].data == tex.mips[0].bytes.data());
      CHECK(bc7->mips[1].width == 4 && bc7->mips[1].size == 16);
    }
    tex.is_srgb = false;
    const auto bc7_linear = scene_texture_from_transcoded(tex);
    CHECK(bc7_linear.has_value() && bc7_linear->format == poko::rhi::SceneTextureFormat::bc7_unorm);

    tex.target = TranscodeTarget::rgba8_uncompressed;
    tex.is_srgb = true;
    const auto rgba_srgb = scene_texture_from_transcoded(tex);
    CHECK(rgba_srgb.has_value() &&
          rgba_srgb->format == poko::rhi::SceneTextureFormat::rgba8_srgb);
    tex.is_srgb = false;
    const auto rgba_linear = scene_texture_from_transcoded(tex);
    CHECK(rgba_linear.has_value() &&
          rgba_linear->format == poko::rhi::SceneTextureFormat::rgba8_unorm);

    tex.target = TranscodeTarget::astc_4x4_rgba;
    CHECK(!scene_texture_from_transcoded(tex).has_value());
    tex.target = TranscodeTarget::etc2_rgba;
    CHECK(!scene_texture_from_transcoded(tex).has_value());

    tex.target = TranscodeTarget::bc7_rgba;
    tex.mips.clear();
    CHECK(!scene_texture_from_transcoded(tex).has_value());
    tex.mips.push_back({4, 4, 16, std::vector<std::uint8_t>(16, 2)});
    tex.width = 0;
    CHECK(!scene_texture_from_transcoded(tex).has_value());
  }

  // R4: uniform light set — legacy-equivalent default, normalization, packing
  // into the nine std140 vec4s, and rejection without mutating the set.
  {
    using namespace poko::rhi;
    SceneLightSet lights;
    CHECK(lights.count() == 1);
    CHECK(lights.ambient() == kDefaultSceneAmbient);
    const auto legacy = lights.data();
    CHECK(legacy[0] == kDefaultSceneAmbient && legacy[3] == 1.0f);
    CHECK(legacy[4] == lights.light(0).direction[0]);
    CHECK(legacy[20] == 1.0f && legacy[21] == 1.0f && legacy[22] == 1.0f);
    const float len = std::sqrt(legacy[4] * legacy[4] + legacy[5] * legacy[5] + legacy[6] * legacy[6]);
    CHECK(len > 0.999f && len < 1.001f);

    SceneLight a;
    a.direction = {0.0f, 0.0f, -3.0f};
    a.color = {1.0f, 0.5f, 0.25f};
    a.intensity = 0.5f;
    SceneLight b;
    b.direction = {0.0f, 2.0f, 0.0f};
    b.color = {0.2f, 0.4f, 0.6f};
    b.intensity = 2.0f;
    const std::array<SceneLight, 2> two{a, b};
    CHECK(lights.set(two, 0.1f));
    CHECK(lights.count() == 2 && lights.ambient() == 0.1f);
    const auto packed = lights.data();
    CHECK(packed[0] == 0.1f && packed[3] == 2.0f);
    CHECK(packed[4] == 0.0f && packed[5] == 0.0f && packed[6] == -1.0f);
    CHECK(packed[20] == 0.5f && packed[21] == 0.25f && packed[22] == 0.125f);
    CHECK(packed[8] == 0.0f && packed[9] == 1.0f && packed[10] == 0.0f);
    CHECK(packed[24] == 0.4f && packed[25] == 0.8f && packed[26] == 1.2f);
    // Unused slots stay zero.
    CHECK(packed[12] == 0.0f && packed[28] == 0.0f);

    // Invalid input keeps the previous set.
    SceneLight zero;
    zero.direction = {0.0f, 0.0f, 0.0f};
    CHECK(!lights.set(std::span<const SceneLight>(&zero, 1), 0.2f));
    SceneLight negative = a;
    negative.intensity = -1.0f;
    CHECK(!lights.set(std::span<const SceneLight>(&negative, 1), 0.2f));
    SceneLight nan_light = a;
    nan_light.direction[1] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!lights.set(std::span<const SceneLight>(&nan_light, 1), 0.2f));
    CHECK(!lights.set(std::span<const SceneLight>(), 0.2f));
    const std::array<SceneLight, kMaxSceneLights + 1> too_many{};
    CHECK(!lights.set(too_many, 0.2f));
    CHECK(!lights.set(two, -0.1f));
    CHECK(lights.count() == 2 && lights.ambient() == 0.1f);

    CHECK(lights.set_direction(1, 3.0f, 4.0f, 0.0f));
    CHECK(lights.light(1).direction[0] > 0.599f && lights.light(1).direction[0] < 0.601f);
    CHECK(lights.light(1).direction[1] > 0.799f && lights.light(1).direction[1] < 0.801f);
    CHECK(!lights.set_direction(2, 0.0f, 1.0f, 0.0f));
    CHECK(!lights.set_direction(0, 0.0f, 0.0f, 0.0f));
    const std::array<SceneLight, 2> single{SceneLight{}};
    CHECK(lights.set(std::span<const SceneLight>(single.data(), 1), 0.25f));
    CHECK(lights.count() == 1);
    CHECK(lights.set_direction(0, 1.0f, 0.0f, 0.0f));
    CHECK(lights.light(0).direction[0] == 1.0f);
  }

  // R4: directional shadow camera — orthographic light view-projection against
  // hand-computed clip positions, and rejection of invalid input.
  {
    using namespace poko::rhi;
    const auto project = [](const std::array<float, 16>& m, float x, float y, float z) {
      return std::array<float, 3>{
          m[0] * x + m[4] * y + m[8] * z + m[12], m[1] * x + m[5] * y + m[9] * z + m[13],
          m[2] * x + m[6] * y + m[10] * z + m[14]};
    };
    std::array<float, 16> cam{};
    // Light straight overhead (exercises the vertical up-vector fallback).
    CHECK(compute_shadow_camera(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f, cam));
    const auto center = project(cam, 0.0f, 0.0f, 0.0f);
    CHECK(std::fabs(center[0]) < 1e-4f && std::fabs(center[1]) < 1e-4f);
    CHECK(std::fabs(center[2] - 0.5f) < 1e-4f);
    // Light side (center + dir*r) is closer to the eye: z = (10-5)/30 = 1/6.
    const auto lit = project(cam, 0.0f, 10.0f, 0.0f);
    CHECK(std::fabs(lit[2] - (1.0f / 6.0f)) < 1e-4f);
    const auto far_side = project(cam, 0.0f, -10.0f, 0.0f);
    CHECK(std::fabs(far_side[2] - (25.0f / 30.0f)) < 1e-4f);
    // Tangent offset at the sphere radius maps to r / (r * 1.05).
    const auto edge = project(cam, 10.0f, 0.0f, 0.0f);
    CHECK(std::fabs(std::fabs(edge[0]) - (10.0f / 10.5f)) < 1e-4f);
    CHECK(std::fabs(edge[1]) < 1e-4f);
    // The fallback up vector is +z, so a +z tangent offset lands on ndc y.
    const auto edge_z = project(cam, 0.0f, 0.0f, 10.0f);
    CHECK(std::fabs(std::fabs(edge_z[1]) - (10.0f / 10.5f)) < 1e-4f);
    // Direction sign: pointing toward +y means the eye sits at +y (above).
    CHECK(project(cam, 0.0f, 5.0f, 0.0f)[2] < center[2]);
    // A horizontal light gives a non-degenerate frame as well.
    CHECK(compute_shadow_camera(1.0f, 0.0f, 0.0f, 0.0f, 1.0f, -8.0f, 14.0f, cam));
    const auto shifted = project(cam, 0.0f, 1.0f, -8.0f);
    CHECK(std::fabs(shifted[0]) < 1e-3f && std::fabs(shifted[1]) < 1e-3f);
    CHECK(std::fabs(shifted[2] - 0.5f) < 1e-3f);

    std::array<float, 16> rejected{};
    CHECK(!compute_shadow_camera(0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f, rejected));
    CHECK(!compute_shadow_camera(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 0.0f, rejected));
    CHECK(!compute_shadow_camera(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, -3.0f, rejected));
    CHECK(!compute_shadow_camera(std::numeric_limits<float>::quiet_NaN(), 1.0f, 0.0f, 0.0f, 0.0f,
                                 0.0f, 10.0f, rejected));
    CHECK(rejected[15] == 0.0f);
  }

  {
    // R1 Android GLES mirror: vulkan_clip_to_gl_depth maps the [0, 1] clip z
    // of the shared camera/shadow matrices to GL's [-1, 1] NDC z (2z - w),
    // leaving x, y and w untouched.
    const auto identity_gl = rhi::vulkan_clip_to_gl_depth(
        std::array<float, 16>{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1});
    CHECK(near(identity_gl[10], 2.0f) && near(identity_gl[14], -1.0f));
    CHECK(near(identity_gl[0], 1.0f) && near(identity_gl[5], 1.0f) && near(identity_gl[15], 1.0f));

    std::array<float, 16> cam{};
    CHECK(rhi::compute_shadow_camera(0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 0.0f, 10.0f, cam));
    const auto gl_cam = rhi::vulkan_clip_to_gl_depth(cam);
    const auto ndc = [](const std::array<float, 16>& m, float x, float y, float z) {
      const float w = m[3] * x + m[7] * y + m[11] * z + m[15];
      return std::array<float, 3>{
          (m[0] * x + m[4] * y + m[8] * z + m[12]) / w,
          (m[1] * x + m[5] * y + m[9] * z + m[13]) / w,
          (m[2] * x + m[6] * y + m[10] * z + m[14]) / w};
    };
    // Same points as the shadow camera test above: [0,1] z 0.5 -> GL 0,
    // 1/6 -> -2/3, 25/30 -> 2/3.
    CHECK(near(ndc(gl_cam, 0.0f, 0.0f, 0.0f)[2], 0.0f));
    CHECK(near(ndc(gl_cam, 0.0f, 10.0f, 0.0f)[2], -2.0f / 3.0f));
    CHECK(near(ndc(gl_cam, 0.0f, -10.0f, 0.0f)[2], 2.0f / 3.0f));
    // x and y stay identical to the Vulkan-convention matrix.
    const auto vk_center = ndc(cam, 10.0f, 0.0f, 0.0f);
    const auto gl_center = ndc(gl_cam, 10.0f, 0.0f, 0.0f);
    CHECK(near(vk_center[0], gl_center[0]) && near(vk_center[1], gl_center[1]));
    CHECK(near(cam[3], gl_cam[3]) && near(cam[7], gl_cam[7]) && near(cam[11], gl_cam[11]) &&
          near(cam[15], gl_cam[15]));
  }

  return g_failures == 0 ? 0 : 1;
}
