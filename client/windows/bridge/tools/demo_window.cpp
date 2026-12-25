// RC-1: the arena demo as a product shell. The 3D arena still draws through
// SDL's geometry renderer, but everything on top of it is PKUI: a real title
// screen, library, in-match HUD, pause, results and settings, all authored as
// assets/ui/*.ui.json and tessellated by sdl_ui_renderer. The match has a bot
// opponent, a 60-second clock and first-to-3 scoring, and a local save keeps
// the player's name, best score and settings between launches.
//
//   pokox_demo_window [--frames N] [--capture out.bmp|out.png] [--size WxH]
//                     [--screen title|library|play|pause|results|settings]
//                     [--autoplay] [--match-seconds S] [--yaw R] [--pitch R] [--dist M]
//                     [--net-url wss://host[:port]] [--net-uid UID]
//                     [--renderer sdl|vulkan]
//
// R1: `--renderer vulkan` draws the arena through VulkanScenePass (depth-tested
// instanced meshes, one directional light) in this same window; the SDL 2D
// path is the fallback when the Vulkan device/shader setup is not available.
// The PKUI overlay stays SDL-only until the shell UI Vulkan pass is wired, so
// Vulkan mode shows the arena and the players without HUD panels, and
// `--capture` is SDL-only.
//
// D22-04: with --net-url the window joins the host's session: its own slot
// fields carry the player pose at 30 Hz, the other slots render from the
// SNAP broadcasts, and a dropped socket reconnects from its ticket. Without
// it the window is offline, exactly as before.
//
// `--frames N` stops after N presented frames and, with `--capture`, writes the
// last frame as a BMP or PNG for evidence runs. `--autoplay` walks Title ->
// Library -> Play without input so a capture can show a finished match.
//
//   WASD walk · mouse drag orbit · wheel zoom · ESC pause/back · UI: mouse or
//   arrows + Enter.

#include "poko/mute/stdlib_camera.hpp"
#include "poko/mute/stdlib_world.hpp"
#include "poko/physics/soft_body.hpp"
#include "poko/render/arena_theme.hpp"
#include "poko/render/camera.hpp"
#include "poko/render/mesh_batcher.hpp"
#include "poko/render/remote_pose_interpolator.hpp"
#include "poko/animation/procedural_pose.hpp"
#include "poko/render/sdl_ui_renderer.hpp"
#include "poko/render/ui_font_atlas.hpp"
#include "poko/resource/pokomesh.hpp"
#include "poko/shell/demo_loop.hpp"
#include "poko/shell/match_state.hpp"
#include "poko/shell/net/demo_net_client.hpp"
#include "poko/shell/save_store.hpp"
#include "poko/shell/ui_screens.hpp"

#if defined(POKO_DEMO_VULKAN)
#include "poko/platform/window/sdl_platform.hpp"
#include "poko/render/scene_texture.hpp"
#include "poko/render/v1_renderer.hpp"
#include "poko/platform/audio/sdl_audio_output.hpp"
#include "poko/resource/asset_store.hpp"
#include "poko/resource/audio_mixer.hpp"
#include "poko/resource/basis_codec.hpp"
#include "poko/rhi/debug/vulkan_diagnostics.hpp"
#include "poko/rhi/device/vulkan_clear_renderer.hpp"
#include "poko/rhi/device/vulkan_scene_pass.hpp"
#endif

#include <SDL3/SDL.h>

#if defined(_WIN32)
#include <process.h> // _getpid: one net uid per window process
#else
#include <unistd.h>  // getpid
#endif

#if defined(POKO_DEMO_WITH_SHELL)
#include "poko/shell/ui_compositor.hpp"

extern "C" {
#include "poko_shell.h"
}
#endif

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace {

constexpr double kTickSeconds = 1.0 / 60.0;
constexpr float kNearPlaneW = 0.05f;
constexpr std::uint32_t kStaticTag = 1;
constexpr std::uint32_t kPlayerTag = 2;
constexpr std::uint32_t kGoalTag = 4;
constexpr std::uint32_t kPillarTag = 8;

// RC-1 product shell: Title -> Library -> Play, with Pause/Settings overlays
// and Results when the match ends.
enum class AppScreen { Title, Library, Play, Pause, Results, Settings };

poko::shell::ScreenId ui_screen(AppScreen screen) {
  switch (screen) {
    case AppScreen::Library:
      return poko::shell::ScreenId::Library;
    case AppScreen::Play:
      return poko::shell::ScreenId::PlayHud;
    case AppScreen::Pause:
      return poko::shell::ScreenId::Pause;
    case AppScreen::Results:
      return poko::shell::ScreenId::Results;
    case AppScreen::Settings:
      return poko::shell::ScreenId::Settings;
    case AppScreen::Title:
      break;
  }
  return poko::shell::ScreenId::Title;
}

std::optional<AppScreen> screen_from_name(std::string_view name) {
  if (name == "title") return AppScreen::Title;
  if (name == "library") return AppScreen::Library;
  if (name == "play") return AppScreen::Play;
  if (name == "pause") return AppScreen::Pause;
  if (name == "results") return AppScreen::Results;
  if (name == "settings") return AppScreen::Settings;
  return std::nullopt;
}

// The window follows the same framing the loop opens its camera with, so a rule
// that leaves the camera alone draws what the shell intended.
constexpr float kFollowHeight =
    static_cast<float>(poko::shell::kDemoFollowHeightRaw) / 65536.0f;
constexpr std::int32_t kFollowHeightRaw = poko::shell::kDemoFollowHeightRaw;
constexpr std::int32_t kFollowDistanceRaw = poko::shell::kDemoFollowDistanceRaw;

bool read_file(const char* path, std::string* out) {
  std::FILE* file = std::fopen(path, "rb");
  if (file == nullptr) return false;
  std::string bytes;
  std::array<char, 4096> chunk{};
  while (const std::size_t got = std::fread(chunk.data(), 1, chunk.size(), file)) {
    bytes.append(chunk.data(), got);
  }
  std::fclose(file);
  *out = std::move(bytes);
  return true;
}

float fx(poko::math::Fixed value) { return static_cast<float>(value.raw()) / 65536.0f; }

poko::math::Fixed fixed_from_double(double value) {
  return poko::math::Fixed::from_raw(static_cast<std::int32_t>(value * 65536.0));
}

// The host keys seats by user id, so two windows must not share one uid.
std::string default_net_uid() {
#if defined(_WIN32)
  return "demo-window-" + std::to_string(_getpid());
#else
  return "demo-window-" + std::to_string(getpid());
#endif
}

struct ScreenPoint {
  float x = 0.0f;
  float y = 0.0f;
  bool valid = false;
};

struct ClipPoint {
  float x = 0.0f;
  float y = 0.0f;
  float w = 0.0f;
};

ClipPoint clip_point(const std::array<float, 16>& m, float x, float y, float z) {
  return ClipPoint{m[0] * x + m[4] * y + m[8] * z + m[12],
                   m[1] * x + m[5] * y + m[9] * z + m[13],
                   m[3] * x + m[7] * y + m[11] * z + m[15]};
}

ScreenPoint to_screen(const ClipPoint& p, float width, float height) {
  if (!(p.w > kNearPlaneW)) return {};
  const float nx = p.x / p.w;
  const float ny = p.y / p.w;
  return ScreenPoint{(nx * 0.5f + 0.5f) * width, (1.0f - (ny * 0.5f + 0.5f)) * height,
                     true};
}

ClipPoint lerp_to_near(const ClipPoint& a, const ClipPoint& b) {
  const float t = (kNearPlaneW - a.w) / (b.w - a.w);
  return ClipPoint{a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, kNearPlaneW};
}

void draw_line(SDL_Renderer* renderer, const std::array<float, 16>& m, float width,
               float height, float x0, float y0, float z0, float x1, float y1, float z1) {
  ClipPoint a = clip_point(m, x0, y0, z0);
  ClipPoint b = clip_point(m, x1, y1, z1);
  if (!(a.w > kNearPlaneW) && !(b.w > kNearPlaneW)) return;
  if (!(a.w > kNearPlaneW)) a = lerp_to_near(a, b);
  if (!(b.w > kNearPlaneW)) b = lerp_to_near(b, a);
  const ScreenPoint pa = to_screen(a, width, height);
  const ScreenPoint pb = to_screen(b, width, height);
  if (!pa.valid || !pb.valid) return;
  SDL_RenderLine(renderer, pa.x, pa.y, pb.x, pb.y);
}

void draw_box(SDL_Renderer* renderer, const std::array<float, 16>& m, float width,
              float height, float cx, float y0, float cz, float half, float top) {
  const float xs[2] = {cx - half, cx + half};
  const float zs[2] = {cz - half, cz + half};
  const float ys[2] = {y0, top};
  for (int xi = 0; xi < 2; ++xi) {
    for (int zi = 0; zi < 2; ++zi) {
      draw_line(renderer, m, width, height, xs[xi], ys[0], zs[zi], xs[xi], ys[1], zs[zi]);
    }
  }
  for (int yi = 0; yi < 2; ++yi) {
    draw_line(renderer, m, width, height, xs[0], ys[yi], zs[0], xs[1], ys[yi], zs[0]);
    draw_line(renderer, m, width, height, xs[0], ys[yi], zs[1], xs[1], ys[yi], zs[1]);
    draw_line(renderer, m, width, height, xs[0], ys[yi], zs[0], xs[0], ys[yi], zs[1]);
    draw_line(renderer, m, width, height, xs[1], ys[yi], zs[0], xs[1], ys[yi], zs[1]);
  }
}

#if POKO_SOFT_BODY
void draw_cloth(SDL_Renderer* renderer, const std::array<float, 16>& m, float width,
                float height, const poko::physics::ClothGrid& cloth) {
  const auto& nodes = cloth.body().nodes();
  SDL_SetRenderDrawColor(renderer, 224, 74, 112, 255);
  for (const poko::physics::SpringConstraint& spring : cloth.body().springs()) {
    const poko::math::Vec3f& a = nodes[spring.a].position;
    const poko::math::Vec3f& b = nodes[spring.b].position;
    draw_line(renderer, m, width, height, a.x, a.y, a.z, b.x, b.y, b.z);
  }
}
#endif

struct SceneMesh {
  std::shared_ptr<const poko::resource::PokoMesh> mesh;
  std::array<float, 9> rotation{};
  std::array<float, 3> translation{};
  std::array<float, 3> scale{1.0f, 1.0f, 1.0f};
  std::array<float, 3> color{0.72f, 0.74f, 0.78f};
  // Mesh-local bounding-sphere radius (unit scale), filled at load time.
  float bounding_radius = 0.0f;
};

std::array<float, 3> mesh_tint(const std::string& key) {
  if (key.find("goal_pad") != std::string::npos) return {0.34f, 0.80f, 0.74f};
  if (key.find("pillar") != std::string::npos) return {0.88f, 0.88f, 0.84f};
  if (key.find("arena_floor") != std::string::npos) return {0.62f, 0.65f, 0.72f};
  return {0.72f, 0.74f, 0.78f};
}

// D22-02: the player entity carries no mesh asset in the arena document, so the
// window loads the character mesh itself and draws it at the entity transform.
constexpr const char* kPlayerMeshPath = "assets/characters/Poko.pmes";

// Poko.md authors the character in studs (5.25 tall); the arena is in metres, so
// one stud becomes 0.28 m and the character stands 1.47 m in the arena.
constexpr float kStudMeters = 0.28f;

// All four player slots share that one mesh; the tint is the only thing that
// tells them apart, so slot N always gets the same colour.
std::array<float, 3> slot_tint(std::size_t slot) {
  static constexpr std::array<std::array<float, 3>, 4> kSlots{{
      {0.94f, 0.80f, 0.36f},
      {0.38f, 0.72f, 0.94f},
      {0.56f, 0.90f, 0.52f},
      {0.94f, 0.52f, 0.62f},
  }};
  return kSlots[slot % kSlots.size()];
}

// Meshes baked with colour carry one RGB triple per vertex; the per-key tint
// stays as the fallback for geometry-only files.
std::array<float, 3> vertex_color(const SceneMesh& scene_mesh, std::uint32_t index) {
  const poko::resource::PokoMesh& mesh = *scene_mesh.mesh;
  if (mesh.colors.size() != mesh.vertices.size() * 3) return scene_mesh.color;
  const std::size_t base = static_cast<std::size_t>(index) * 3;
  return {mesh.colors[base], mesh.colors[base + 1], mesh.colors[base + 2]};
}

std::array<float, 3> normalize3(std::array<float, 3> v) {
  const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
  if (!(len > 0.0f)) return {0.0f, 1.0f, 0.0f};
  return {v[0] / len, v[1] / len, v[2] / len};
}

void load_scene_meshes(const poko::shell::DemoLoop& loop, std::vector<SceneMesh>* out) {
  std::unordered_map<std::string, std::shared_ptr<const poko::resource::PokoMesh>> cache;
  const poko::scene::World& world = loop.scene_world();
  for (std::size_t i = 0; i < world.entity_count(); ++i) {
    const poko::scene::EntityView& view = world.at(i);
    if (!view.mesh.valid()) continue;
    const std::string key(loop.assets().key(view.mesh));
    if (key.empty()) continue;
    auto found = cache.find(key);
    if (found == cache.end()) {
      std::string error;
      std::shared_ptr<const poko::resource::PokoMesh> mesh =
          poko::resource::load_pokomesh(key, &error);
      if (mesh == nullptr) {
        std::fprintf(stderr, "demo window: mesh %s: %s\n", key.c_str(), error.c_str());
        continue;
      }
      found = cache.emplace(key, std::move(mesh)).first;
    }
    const poko::scene::WorldTransform& wt = world.world_transform(i);
    SceneMesh draw;
    draw.mesh = found->second;
    for (int row = 0; row < 3; ++row) {
      for (int column = 0; column < 3; ++column) {
        draw.rotation[row * 3 + column] = fx(wt.rotation.m[row][column]);
      }
    }
    draw.translation = {fx(wt.translation.x), fx(wt.translation.y), fx(wt.translation.z)};
    draw.scale = {fx(wt.scale.x), fx(wt.scale.y), fx(wt.scale.z)};
    draw.color = mesh_tint(key);
    draw.bounding_radius = poko::resource::pokomesh_bounding_radius(*found->second);
    out->push_back(std::move(draw));
  }
  std::fprintf(stderr, "demo window: %zu scene mesh(es) loaded\n", out->size());
}

void draw_scene_meshes(SDL_Renderer* renderer, const std::array<float, 16>& m, float width,
                       float height, const std::array<float, 3>& eye,
                       const std::array<float, 3>& light, const std::vector<SceneMesh>& meshes) {
  struct Triangle {
    SDL_Vertex vertex[3];
    float depth = 0.0f;
  };
  std::size_t triangle_count = 0;
  for (const SceneMesh& scene_mesh : meshes) {
    triangle_count += scene_mesh.mesh->indices.size() / 3;
  }
  std::vector<Triangle> triangles;
  triangles.reserve(triangle_count);
  // R3: mesh-level cull before the per-triangle loop. Sphere radii are in
  // metres at unit scale, scaled by the mesh's largest axis scale.
  const auto frustum = poko::render::extract_frustum_planes(m);
  for (const SceneMesh& scene_mesh : meshes) {
    const float scale_max = std::max({std::abs(scene_mesh.scale[0]),
                                      std::abs(scene_mesh.scale[1]),
                                      std::abs(scene_mesh.scale[2])});
    if (!poko::render::sphere_in_frustum(scene_mesh.translation,
                                         scene_mesh.bounding_radius * scale_max, frustum)) {
      continue;
    }
    const poko::resource::PokoMesh& mesh = *scene_mesh.mesh;
    const std::array<float, 9>& r = scene_mesh.rotation;
    for (std::size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
      ClipPoint clip[3];
      std::array<std::array<float, 3>, 3> normals{};
      std::array<std::array<float, 3>, 3> world{};
      bool onscreen = true;
      for (int k = 0; k < 3; ++k) {
        const poko::resource::PokoMeshVertex& vertex = mesh.vertices[mesh.indices[i + k]];
        const float x = vertex.position[0] * scene_mesh.scale[0];
        const float y = vertex.position[1] * scene_mesh.scale[1];
        const float z = vertex.position[2] * scene_mesh.scale[2];
        const float world_x = r[0] * x + r[1] * y + r[2] * z + scene_mesh.translation[0];
        const float world_y = r[3] * x + r[4] * y + r[5] * z + scene_mesh.translation[1];
        const float world_z = r[6] * x + r[7] * y + r[8] * z + scene_mesh.translation[2];
        world[k] = {world_x, world_y, world_z};
        normals[k] = normalize3({r[0] * vertex.normal[0] + r[1] * vertex.normal[1] +
                                     r[2] * vertex.normal[2],
                                 r[3] * vertex.normal[0] + r[4] * vertex.normal[1] +
                                     r[5] * vertex.normal[2],
                                 r[6] * vertex.normal[0] + r[7] * vertex.normal[1] +
                                     r[8] * vertex.normal[2]});
        clip[k] = clip_point(m, world_x, world_y, world_z);
        onscreen = onscreen && clip[k].w > kNearPlaneW;
      }
      if (!onscreen) continue;
      const std::array<float, 3> facing_normal{
          normals[0][0] + normals[1][0] + normals[2][0],
          normals[0][1] + normals[1][1] + normals[2][1],
          normals[0][2] + normals[1][2] + normals[2][2]};
      const float facing = facing_normal[0] * (eye[0] - world[0][0]) +
                           facing_normal[1] * (eye[1] - world[0][1]) +
                           facing_normal[2] * (eye[2] - world[0][2]);
      if (!(facing > 0.0f)) continue;
      const ScreenPoint pa = to_screen(clip[0], width, height);
      const ScreenPoint pb = to_screen(clip[1], width, height);
      const ScreenPoint pc = to_screen(clip[2], width, height);
      if (!pa.valid || !pb.valid || !pc.valid) continue;
      const float area = (pb.x - pa.x) * (pc.y - pa.y) - (pb.y - pa.y) * (pc.x - pa.x);
      if (std::abs(area) < 0.01f) continue;
      Triangle triangle;
      // Painter's order: key on the farthest corner so a large ground triangle
      // cannot be drawn over a small raised detail it passes under.
      triangle.depth = std::max(clip[0].w, std::max(clip[1].w, clip[2].w));
      const ScreenPoint screen[3] = {pa, pb, pc};
      for (int k = 0; k < 3; ++k) {
        const float lambert =
            0.32f + 0.68f * std::max(0.0f, normals[k][0] * light[0] +
                                               normals[k][1] * light[1] +
                                               normals[k][2] * light[2]);
        triangle.vertex[k].position = SDL_FPoint{screen[k].x, screen[k].y};
        const std::array<float, 3> base = vertex_color(scene_mesh, mesh.indices[i + k]);
        triangle.vertex[k].color = SDL_FColor{base[0] * lambert, base[1] * lambert,
                                              base[2] * lambert, 1.0f};
        triangle.vertex[k].tex_coord = SDL_FPoint{0.0f, 0.0f};
      }
      triangles.push_back(triangle);
    }
  }
  std::sort(triangles.begin(), triangles.end(),
            [](const Triangle& a, const Triangle& b) { return a.depth > b.depth; });
  std::vector<SDL_Vertex> vertices;
  vertices.reserve(triangles.size() * 3);
  for (const Triangle& triangle : triangles) {
    vertices.push_back(triangle.vertex[0]);
    vertices.push_back(triangle.vertex[1]);
    vertices.push_back(triangle.vertex[2]);
  }
  SDL_SetRenderDrawBlendMode(renderer, SDL_BLENDMODE_NONE);
  if (!vertices.empty()) {
    SDL_RenderGeometry(renderer, nullptr, vertices.data(), static_cast<int>(vertices.size()),
                       nullptr, 0);
  }
}

bool write_bmp(const std::string& path, SDL_Surface* frame) {
  SDL_Surface* rgba = SDL_ConvertSurface(frame, SDL_PIXELFORMAT_RGBA32);
  if (rgba == nullptr) return false;
  const int w = rgba->w;
  const int h = rgba->h;
  const int row = w * 3;
  const int pad = (4 - (row % 4)) % 4;
  const std::uint32_t pixels = static_cast<std::uint32_t>((row + pad) * h);
  std::FILE* out = std::fopen(path.c_str(), "wb");
  if (out == nullptr) {
    SDL_DestroySurface(rgba);
    return false;
  }
  std::uint8_t header[54] = {};
  const auto put16 = [&header](int at, std::uint32_t v) {
    header[at] = static_cast<std::uint8_t>(v & 0xFF);
    header[at + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
  };
  const auto put32 = [&header](int at, std::uint32_t v) {
    header[at] = static_cast<std::uint8_t>(v & 0xFF);
    header[at + 1] = static_cast<std::uint8_t>((v >> 8) & 0xFF);
    header[at + 2] = static_cast<std::uint8_t>((v >> 16) & 0xFF);
    header[at + 3] = static_cast<std::uint8_t>((v >> 24) & 0xFF);
  };
  header[0] = 'B';
  header[1] = 'M';
  put32(2, 54 + pixels);
  put32(10, 54);
  put32(14, 40);
  put32(18, static_cast<std::uint32_t>(w));
  put32(22, static_cast<std::uint32_t>(h));
  put16(26, 1);
  put16(28, 24);
  put32(34, pixels);
  bool ok = std::fwrite(header, 1, sizeof(header), out) == sizeof(header);
  const std::uint8_t padding[3] = {0, 0, 0};
  for (int y = h - 1; ok && y >= 0; --y) {
    const auto* src = static_cast<const std::uint8_t*>(rgba->pixels) +
                      static_cast<std::size_t>(y) * rgba->pitch;
    for (int x = 0; ok && x < w; ++x) {
      const std::uint8_t bgr[3] = {src[x * 4 + 2], src[x * 4 + 1], src[x * 4]};
      ok = std::fwrite(bgr, 1, sizeof(bgr), out) == sizeof(bgr);
    }
    if (ok && pad != 0) ok = std::fwrite(padding, 1, pad, out) == static_cast<std::size_t>(pad);
  }
  std::fclose(out);
  SDL_DestroySurface(rgba);
  return ok;
}

bool write_frame(const std::string& path, SDL_Surface* frame) {
  if (path.size() >= 4 && path.compare(path.size() - 4, 4, ".png") == 0) {
    return SDL_SavePNG(frame, path.c_str());
  }
  return write_bmp(path, frame);
}

#if defined(POKO_DEMO_VULKAN)
// R1: the product-window GPU scene path. VulkanScenePass owns the swapchain
// frame (depth-tested instanced meshes, one directional light); meshes are
// uploaded once from the same PMES data the SDL path draws.
struct VulkanSceneHost {
  poko::platform::SdlPlatform platform;
  poko::rhi::VulkanDiagnostics diagnostics;
  poko::rhi::VulkanClearRenderer renderer;
  std::unique_ptr<poko::rhi::VulkanScenePass> pass;
  poko::render::V1RendererSession session{poko::render::V1RendererBackend::vulkan_scene, false};
  std::unordered_map<const poko::resource::PokoMesh*, std::uint32_t> mesh_ids;
  std::vector<poko::rhi::MeshVertex> upload_vertices;
  std::vector<poko::render::RenderMeshItem> items;
  std::vector<poko::rhi::SceneBatch> scene_batches;
  poko::resource::AssetStore asset_store;
  bool diagnostics_started = false;

  bool initialize(int window_width, int window_height,
                  const std::vector<SceneMesh>& static_meshes,
                  const poko::resource::PokoMesh* player_mesh) {
    if (platform.initialize() != poko::platform::PlatformError::none ||
        platform.create_window({"PokoX - arena demo (Vulkan)",
                                static_cast<std::uint32_t>(std::max(window_width, 1)),
                                static_cast<std::uint32_t>(std::max(window_height, 1)),
                                poko::platform::WindowGraphicsApi::vulkan}) !=
            poko::platform::PlatformError::none) {
      std::fprintf(stderr, "demo window: Vulkan window failed: %s\n", SDL_GetError());
      release();
      return false;
    }
    if (diagnostics.start() != poko::rhi::DiagnosticsError::none) {
      std::fputs("demo window: Vulkan diagnostics failed\n", stderr);
      release();
      return false;
    }
    diagnostics_started = true;
    poko::rhi::ClearConfig config{};
    config.enable_depth = true;
    config.defer_failed_cleanup = true;
    const auto created = renderer.initialize(platform, config);
    if (created != poko::rhi::RenderError::none || diagnostics.messages().errors) {
      std::fprintf(stderr, "demo window: Vulkan renderer setup failed (%u)\n",
                   static_cast<unsigned>(created));
      release();
      return false;
    }
    try {
      pass = std::make_unique<poko::rhi::VulkanScenePass>(POKO_SCENE_VERTEX_SPV,
                                                           POKO_SCENE_FRAGMENT_SPV, diagnostics);
    } catch (const std::exception& error) {
      std::fprintf(stderr, "demo window: Vulkan scene pass failed: %s\n", error.what());
      release();
      return false;
    } catch (...) {
      std::fputs("demo window: Vulkan scene pass failed\n", stderr);
      release();
      return false;
    }
    for (const SceneMesh& scene_mesh : static_meshes) {
      if (scene_mesh.mesh && !upload(*scene_mesh.mesh)) {
        release();
        return false;
      }
    }
    if (player_mesh != nullptr && !upload(*player_mesh)) {
      release();
      return false;
    }
    if (diagnostics.messages().errors) {
      release();
      return false;
    }
    return true;
  }

  bool upload(const poko::resource::PokoMesh& mesh) {
    if (mesh_ids.find(&mesh) != mesh_ids.end()) return true;
    if (mesh.vertices.empty() || mesh.indices.empty()) return false;
    upload_vertices.resize(mesh.vertices.size());
    const bool has_uvs = mesh.uvs.size() == mesh.vertices.size() * 2;
    for (std::size_t i = 0; i < mesh.vertices.size(); ++i) {
      for (int axis = 0; axis < 3; ++axis) {
        upload_vertices[i].position[axis] = mesh.vertices[i].position[axis];
        upload_vertices[i].normal[axis] = mesh.vertices[i].normal[axis];
      }
      upload_vertices[i].uv[0] = has_uvs ? mesh.uvs[i * 2] : 0.0f;
      upload_vertices[i].uv[1] = has_uvs ? mesh.uvs[i * 2 + 1] : 0.0f;
    }
    const auto id = static_cast<std::uint32_t>(mesh_ids.size());
    try {
      pass->set_mesh(id, upload_vertices.data(), upload_vertices.size(), mesh.indices.data(),
                     mesh.indices.size());
    } catch (const std::exception& error) {
      std::fprintf(stderr, "demo window: Vulkan mesh upload failed: %s\n", error.what());
      return false;
    } catch (...) {
      return false;
    }
    mesh_ids.emplace(&mesh, id);
    return true;
  }

  // R4: forward the uniform light set to the scene pass.
  bool set_lights(std::span<const poko::rhi::SceneLight> lights, float ambient) {
    return pass != nullptr && pass->set_lights(lights, ambient);
  }

  // R4: forward the directional shadow camera to the scene pass.
  bool set_shadow(float dx, float dy, float dz, float cx, float cy, float cz, float radius) {
    return pass != nullptr && pass->set_shadow(dx, dy, dz, cx, cy, cz, radius);
  }

  // R2: decode a KTX2/Basis texture through the AssetStore and bind it as the
  // scene pass base-colour texture. Desktop Vulkan supports BC7.
  bool load_texture(const std::string& path, std::string* error) {
    const poko::resource::GpuCaps caps{false, true, false};
    const auto target = poko::resource::select_target(poko::resource::BasisMode::uastc, caps);
    std::string load_error;
    const auto handle = asset_store.acquire(
        "tex:" + path,
        [&](const std::string&) -> poko::resource::AssetPayload {
          return poko::resource::load_transcoded_texture(path, target, &load_error);
        },
        error);
    const auto payload = handle.typed<poko::resource::TranscodedTexture>();
    if (!handle.valid() || !payload) {
      if (error != nullptr && error->empty())
        *error = load_error.empty() ? "texture load failed" : load_error;
      return false;
    }
    const auto desc = poko::render::scene_texture_from_transcoded(*payload);
    if (!desc.has_value()) {
      if (error != nullptr)
        *error = std::string("unsupported transcode target ") +
                 poko::resource::transcode_target_name(payload->target);
      return false;
    }
    if (!pass->set_texture(*desc)) {
      if (error != nullptr) *error = "texture descriptor rejected by the scene pass";
      return false;
    }
    return true;
  }

  // One Vulkan frame: cull + batch this frame's meshes, upload instances, draw.
  poko::render::V1FrameResult draw_frame(const std::array<float, 16>& view_proj,
                                         const std::array<float, 3>& eye,
                                         const std::array<float, 3>& light,
                                         const std::vector<SceneMesh>& meshes) {
    items.clear();
    items.reserve(meshes.size());
    for (const SceneMesh& scene_mesh : meshes) {
      if (!scene_mesh.mesh) continue;
      const auto found = mesh_ids.find(scene_mesh.mesh.get());
      if (found == mesh_ids.end()) continue;
      const auto& r = scene_mesh.rotation;
      const float sx = scene_mesh.scale[0];
      const float sy = scene_mesh.scale[1];
      const float sz = scene_mesh.scale[2];
      poko::render::RenderMeshItem item;
      item.mesh_id = found->second;
      item.center = scene_mesh.translation;
      item.bounding_radius =
          scene_mesh.bounding_radius * std::max({std::abs(sx), std::abs(sy), std::abs(sz)});
      // Column-major T * R * S from the row-major rotation the SDL path uses.
      item.model_matrix = {r[0] * sx, r[3] * sx, r[6] * sx, 0.0f,
                           r[1] * sy, r[4] * sy, r[7] * sy, 0.0f,
                           r[2] * sz, r[5] * sz, r[8] * sz, 0.0f,
                           scene_mesh.translation[0], scene_mesh.translation[1],
                           scene_mesh.translation[2], 1.0f};
      items.push_back(item);
    }
    (void)pass->set_light_direction(light[0], light[1], light[2]);
    const auto planes = poko::render::extract_frustum_planes(view_proj);
    poko::render::MeshBatchOutput batched;
    poko::render::MeshBatchConfig batch_config{};
    batch_config.camera_position = eye;
    poko::render::build_instanced_mesh_batches(items, planes, batched, batch_config);
    pass->set_view_proj(view_proj.data());
    pass->set_instances(batched.instance_matrices.data(), batched.instance_matrices.size());
    scene_batches.clear();
    scene_batches.reserve(batched.batches.size());
    for (const poko::render::InstancedMeshBatch& batch : batched.batches) {
      scene_batches.push_back({batch.mesh_id, batch.instance_offset, batch.instance_count});
    }
    switch (pass->draw_and_present(renderer, scene_batches)) {
      case poko::rhi::RenderError::none: return poko::render::V1FrameResult::presented;
      case poko::rhi::RenderError::not_drawable: return poko::render::V1FrameResult::skipped;
      case poko::rhi::RenderError::resize_required:
      case poko::rhi::RenderError::resize_attempted: return poko::render::V1FrameResult::resized;
      default: return poko::render::V1FrameResult::device_lost;
    }
  }

  void release() {
    pass.reset();
    (void)renderer.shutdown_checked();
    if (diagnostics_started) diagnostics.stop();
    diagnostics_started = false;
    platform.shutdown();
  }
};
#endif

}  // namespace

int main(int argc, char** argv) {
  int frames_left = -1;
  std::string capture_path;
  int width = 1280;
  int height = 720;
  float view_yaw = std::numeric_limits<float>::quiet_NaN();
  float view_pitch = std::numeric_limits<float>::quiet_NaN();
  float view_distance = std::numeric_limits<float>::quiet_NaN();
  AppScreen start_screen = AppScreen::Title;
  bool autoplay = false;
  bool show_cloth = false;
  bool show_shell = false;
  double match_seconds = 60.0;
  std::string net_url = "wss://raftthecrab-pokox.hf.space";
  std::string net_uid;
  std::string renderer_choice = "sdl";
  [[maybe_unused]] std::string texture_path;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg = argv[i];
    if (arg == "--frames" && i + 1 < argc) {
      frames_left = std::atoi(argv[++i]);
    } else if (arg == "--capture" && i + 1 < argc) {
      capture_path = argv[++i];
    } else if (arg == "--size" && i + 1 < argc) {
      const std::string size = argv[++i];
      const std::size_t x = size.find('x');
      if (x != std::string::npos) {
        width = std::atoi(size.substr(0, x).c_str());
        height = std::atoi(size.substr(x + 1).c_str());
      }
    } else if (arg == "--screen" && i + 1 < argc) {
      const auto named = screen_from_name(argv[++i]);
      if (!named.has_value()) {
        std::fprintf(stderr, "demo window: unknown screen name (title, library, play, "
                             "pause, results, settings)\n");
        return 1;
      }
      start_screen = *named;
    } else if (arg == "--autoplay") {
      autoplay = true;
    } else if (arg == "--egui") {
      show_shell = true;
    } else if (arg == "--cloth") {
      show_cloth = true;
    } else if (arg == "--match-seconds" && i + 1 < argc) {
      match_seconds = std::atof(argv[++i]);
    } else if (arg == "--yaw" && i + 1 < argc) {
      view_yaw = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--pitch" && i + 1 < argc) {
      view_pitch = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--dist" && i + 1 < argc) {
      view_distance = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--net-url" && i + 1 < argc) {
      net_url = argv[++i];
    } else if (arg == "--net-uid" && i + 1 < argc) {
      net_uid = argv[++i];
    } else if (arg == "--renderer" && i + 1 < argc) {
      renderer_choice = argv[++i];
      if (renderer_choice != "sdl" && renderer_choice != "vulkan") {
        std::fprintf(stderr, "demo window: --renderer expects sdl or vulkan\n");
        return 1;
      }
    } else if (arg == "--texture" && i + 1 < argc) {
      texture_path = argv[++i];
    } else {
      std::fprintf(stderr,
                   "usage: %s [--frames N] [--capture out.bmp|out.png] [--size WxH]"
                   " [--screen NAME] [--autoplay] [--match-seconds S] [--cloth] [--egui]"
                   " [--yaw R] [--pitch R] [--dist M] [--net-url wss://host[:port]]"
                   " [--net-uid UID] [--renderer sdl|vulkan] [--texture path.ktx2]\n",
                   argv[0]);
      return 1;
    }
  }
  if (match_seconds <= 0.0) match_seconds = 60.0;
  [[maybe_unused]] const bool want_vulkan = renderer_choice == "vulkan";
#if !defined(POKO_DEMO_VULKAN)
  if (want_vulkan) {
    std::fprintf(stderr, "demo window: this build has no Vulkan scene pass (POKO_DEMO_VULKAN)\n");
    return 1;
  }
#endif

  std::string scene_bytes;
  std::string rule_source;
  if (!read_file("assets/scenes/arena_demo.pkx", &scene_bytes) ||
      !read_file("assets/rules/demo_arena_score.mute", &rule_source)) {
    std::fprintf(stderr, "demo window: run from the repository root\n");
    return 1;
  }

  poko::shell::DemoLoop loop;
  std::string error;
  if (!loop.open(scene_bytes, "demo_arena_score", rule_source, &error)) {
    std::fprintf(stderr, "demo window: loop failed to open: %s\n", error.c_str());
    return 1;
  }

  std::vector<SceneMesh> scene_meshes;
  load_scene_meshes(loop, &scene_meshes);

  std::shared_ptr<const poko::resource::PokoMesh> player_mesh;
  {
    std::string mesh_error;
    player_mesh = poko::resource::load_pokomesh(kPlayerMeshPath, &mesh_error);
    if (player_mesh == nullptr) {
      std::fprintf(stderr, "demo window: %s: %s (players stay wireframe boxes)\n",
                   kPlayerMeshPath, mesh_error.c_str());
    } else {
      std::fprintf(stderr, "demo window: player mesh %s: %zu vertices, %zu triangles\n",
                   kPlayerMeshPath, player_mesh->vertices.size(),
                   player_mesh->indices.size() / 3);
    }
  }

  // D22-04a: the multiplayer session. Empty --net-url -> disabled; the
  // window runs offline exactly as before, and the net path degrades, never
  // crashes. The default endpoint is the hosted demo Space over wss://.
  poko::shell::net::DemoNetClient net(
      net_url, net_uid.empty() ? default_net_uid() : net_uid);

#if POKO_SOFT_BODY
  auto cloth = poko::physics::ClothGrid::create(
      poko::math::Vec3f{-0.60f, 2.20f, -5.35f}, 7, 6, 0.20f, 0.82f);
  if (!cloth.has_value()) {
    std::fprintf(stderr, "demo window: soft-body banner failed to initialize\n");
    return 1;
  }
  for (std::uint32_t col = 1; col + 1 < cloth->cols(); ++col) {
    cloth->pin_node(col, 0, false);
  }
  cloth->body().set_damping(0.992f);
#endif

  SDL_Window* window = nullptr;
  SDL_Renderer* renderer = nullptr;
  bool vk_active = false;
#if defined(POKO_DEMO_VULKAN)
  std::optional<VulkanSceneHost> vk_scene;
  if (want_vulkan) {
    vk_scene.emplace();
    if (vk_scene->initialize(width, height, scene_meshes, player_mesh.get())) {
      // R4: key + cool fill light. The key keeps the legacy light direction.
      const poko::rhi::SceneLight key{};
      poko::rhi::SceneLight fill;
      fill.direction = {-0.55f, 0.35f, -0.76f};
      fill.color = {0.55f, 0.68f, 0.90f};
      fill.intensity = 0.35f;
      const std::array<poko::rhi::SceneLight, 2> scene_lights{key, fill};
      if (!vk_scene->set_lights(scene_lights, 0.22f))
        std::fprintf(stderr, "demo window: scene light set rejected\n");
      // R4: the key light casts a shadow over the whole arena.
      if (!vk_scene->set_shadow(key.direction[0], key.direction[1], key.direction[2],
                                0.0f, 1.0f, -8.0f, 14.0f))
        std::fprintf(stderr, "demo window: shadow camera rejected\n");
      if (!texture_path.empty()) {
        std::string texture_error;
        if (vk_scene->load_texture(texture_path, &texture_error)) {
          std::fprintf(stderr, "demo window: scene texture %s loaded\n", texture_path.c_str());
        } else {
          std::fprintf(stderr, "demo window: scene texture %s failed: %s\n", texture_path.c_str(),
                       texture_error.c_str());
        }
      }
      vk_active = true;
      window = vk_scene->platform.native_window();
    } else {
      std::fprintf(stderr, "demo window: falling back to the SDL renderer\n");
      vk_scene.reset();
    }
  }
#endif
  if (!vk_active) {
    if (!SDL_Init(SDL_INIT_VIDEO)) {
      std::fprintf(stderr, "demo window: SDL video init failed: %s\n", SDL_GetError());
      return 1;
    }
    window = SDL_CreateWindow("PokoX - arena demo (live camera track)", width, height,
                              SDL_WINDOW_RESIZABLE);
    if (window == nullptr) {
      std::fprintf(stderr, "demo window: window failed: %s\n", SDL_GetError());
      SDL_Quit();
      return 1;
    }
    renderer = SDL_CreateRenderer(window, nullptr);
    if (renderer != nullptr) (void)SDL_SetRenderVSync(renderer, 1);
    if (renderer == nullptr) {
      std::fprintf(stderr, "demo window: renderer failed: %s\n", SDL_GetError());
      SDL_DestroyWindow(window);
      SDL_Quit();
      return 1;
    }
  }

  // --- RC-1 shell: fonts, screens, save and match -------------------------
  std::string ui_error;
  std::string regular_ttf;
  std::string strong_ttf;
  const auto ui_fail = [&](const char* what) {
    std::fprintf(stderr, "demo window: %s\n", what);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  };
  if (!read_file("assets/fonts/Inter-Regular.ttf", &regular_ttf) ||
      !read_file("assets/fonts/Inter-SemiBold.ttf", &strong_ttf)) {
    return ui_fail("missing assets/fonts/Inter-*.ttf");
  }
  const auto regular_atlas = poko::render::FontAtlas::load(
      std::span<const std::uint8_t>(
          reinterpret_cast<const std::uint8_t*>(regular_ttf.data()), regular_ttf.size()),
      24.0f, &ui_error);
  if (!regular_atlas.has_value()) return ui_fail(ui_error.c_str());
  const auto strong_atlas = poko::render::FontAtlas::load(
      std::span<const std::uint8_t>(
          reinterpret_cast<const std::uint8_t*>(strong_ttf.data()), strong_ttf.size()),
      30.0f, &ui_error);
  if (!strong_atlas.has_value()) return ui_fail(ui_error.c_str());
  SDL_Texture* regular_texture = nullptr;
  SDL_Texture* strong_texture = nullptr;
  if (renderer != nullptr &&
      (!poko::render::create_font_texture(renderer, *regular_atlas, &regular_texture, &ui_error) ||
       !poko::render::create_font_texture(renderer, *strong_atlas, &strong_texture, &ui_error))) {
    return ui_fail(ui_error.c_str());
  }

  poko::shell::UiScreens screens;
  if (!screens.load("assets/ui", &ui_error)) return ui_fail(ui_error.c_str());
  screens.resize(width, height);

  poko::shell::SaveStore save_store = poko::shell::SaveStore::default_location();
  poko::shell::SaveData save = save_store.load();
  // A2: SDL3 audio output pulling the mixer at 48 kHz stereo float; bus
  // volumes come from the persisted save.
  poko::resource::AudioMixer mixer(poko::resource::kMaxVoicesWindows);
  mixer.set_master_gain(save.master_volume);
  mixer.set_bus_gain(poko::resource::AudioBus::music, save.music_volume);
  mixer.set_bus_gain(poko::resource::AudioBus::sfx, save.sfx_volume);
  mixer.set_bus_gain(poko::resource::AudioBus::ui, save.ui_volume);
  poko::platform::SdlAudioOutput audio_output;
  {
    std::string audio_error;
    if (audio_output.open(
            &mixer,
            [](void* user, std::span<float> out) {
              static_cast<poko::resource::AudioMixer*>(user)->mix(out);
            },
            &audio_error) != poko::platform::AudioError::none)
      std::fprintf(stderr, "demo window: audio output unavailable: %s\n", audio_error.c_str());
  }
  std::vector<float> startup_chime(960, 0.0f);
  for (std::size_t i = 0; i < startup_chime.size(); ++i)
    startup_chime[i] =
        0.25f * std::sin(6.2831853f * 440.0f * static_cast<float>(i) / 48000.0f);
  poko::resource::AudioVoiceDesc chime_desc;
  chime_desc.clip_id = 1;
  chime_desc.bus = poko::resource::AudioBus::ui;
  chime_desc.gain = 0.5f;
  chime_desc.fade_in_frames = 16;
  chime_desc.mono_pcm_48k = startup_chime;
  (void)mixer.play(chime_desc);
  const auto difficulty_name = [](int level) {
    switch (level % 3) {
      case 0:
        return "NORMAL";
      case 1:
        return "HARD";
      default:
        return "EASY";
    }
  };
  const auto apply_difficulty = [&](poko::shell::MatchConfig& config, int level) {
    switch (level % 3) {
      case 0:
        config.bot_speed = 4.1;
        config.bot_wobble = 0.35;
        break;
      case 1:
        config.bot_speed = 5.0;
        config.bot_wobble = 0.20;
        break;
      default:
        config.bot_speed = 3.4;
        config.bot_wobble = 0.45;
        break;
    }
  };

  poko::shell::MatchState match;
  poko::shell::MatchConfig match_config;
  match_config.duration_ticks = static_cast<int>(match_seconds * 60.0 + 0.5);
  apply_difficulty(match_config, save.difficulty);
  poko::shell::MatchOutcome last_outcome = poko::shell::MatchOutcome::running;
  std::uint32_t bot_handle = 0;
  int matches_played = 0;

  AppScreen screen = start_screen;
  AppScreen settings_return = AppScreen::Title;

  const auto start_match = [&]() {
    match_config.duration_ticks = static_cast<int>(match_seconds * 60.0 + 0.5);
    apply_difficulty(match_config, save.difficulty);
    const auto to_fixed = [](double value) {
      return poko::math::Fixed::from_raw(static_cast<std::int32_t>(value * 65536.0));
    };
    const poko::math::FixedVec3 spawn{to_fixed(match_config.bot_spawn_x), poko::math::Fixed::zero(),
                                      to_fixed(match_config.bot_spawn_z)};
    if (bot_handle == 0) {
      bot_handle = loop.spawn_bot(spawn);
    } else {
      (void)loop.move_bot(bot_handle, spawn, poko::math::Fixed::zero());
    }
    match.start(match_config, 0x5EEDu + static_cast<std::uint32_t>(matches_played) * 7919u);
    last_outcome = poko::shell::MatchOutcome::running;
    ++matches_played;
  };

  const auto refresh_text = [&]() {
    char clock_text[16] = {};
    (void)poko::shell::MatchState::format_clock(match.ticks_left(), clock_text);
    screens.text["hud.timer.panel"] = clock_text;
    char score_text[32] = {};
    std::snprintf(score_text, sizeof(score_text), "%d - %d", match.player_goals(),
                  match.bot_goals());
    screens.text["hud.score.panel"] = score_text;
    screens.ratio["hud.health"] = static_cast<float>(match.health() / 100.0);
    char health_text[16] = {};
    std::snprintf(health_text, sizeof(health_text), "%d",
                  static_cast<int>(std::ceil(match.health())));
    screens.text["hud.health.label"] = health_text;
    screens.text["hud.best"] = "BEST " + std::to_string(save.best_score);
    screens.text["library.best"] = "BEST " + std::to_string(save.best_score);
    screens.text["title.name"] = save.name;
    screens.text["settings.name"] = save.name;
    screens.text["settings.difficulty"] =
        std::string("DIFFICULTY · ") + difficulty_name(save.difficulty);
    screens.ratio["settings.track"] = save.camera_tracking ? 1.0f : 0.0f;
  };

  const auto show_results = [&]() {
    char detail[48] = {};
    std::snprintf(detail, sizeof(detail), "FINAL %d - %d", match.player_goals(), match.bot_goals());
    screens.text["results.detail"] = detail;
    screens.text["results.headline"] = last_outcome == poko::shell::MatchOutcome::player_won
                                           ? "VICTORY"
                                       : last_outcome == poko::shell::MatchOutcome::draw ? "DRAW"
                                                                                        : "DEFEAT";
    screens.text["results.points"] = "BEST " + std::to_string(save.best_score);
  };

  const auto finish_match = [&]() {
    last_outcome = match.outcome();
    if (match.player_goals() > save.best_score) {
      save.best_score = match.player_goals();
      std::string save_error;
      if (!save_store.save(save, &save_error)) {
        std::fprintf(stderr, "demo window: save failed: %s\n", save_error.c_str());
      }
    }
    refresh_text();
    show_results();
    screen = AppScreen::Results;
  };

  refresh_text();
  show_results();

  if (screen == AppScreen::Play || screen == AppScreen::Pause) start_match();

  const auto script_aim = loop.camera();
  poko::mute::CameraView aim = script_aim.value_or(poko::mute::CameraView{});
  if (!script_aim.has_value()) {
    aim.yaw = poko::math::Fixed::from_raw(39322);
    aim.pitch = poko::math::Fixed::from_raw(22938);
    aim.distance = poko::math::Fixed::from_raw(kFollowDistanceRaw);
  }
  float yaw = fx(aim.yaw);
  float pitch = fx(aim.pitch);
  float distance = fx(aim.distance);
  if (std::isfinite(view_yaw)) yaw = view_yaw;
  if (std::isfinite(view_pitch)) pitch = view_pitch;
  if (std::isfinite(view_distance)) distance = view_distance;
  const std::vector<std::uint32_t> player_query = poko::mute::world_query(loop.world(), kPlayerTag);

  // Seed the follow target with the spawn, not the arena centre: the arena has a
  // pillar on the origin, so a centre target opens on the pillar's inside face
  // until the follow filter catches up with the player.
  float target_x = 0.0f;
  float target_z = 0.0f;
  if (!player_query.empty()) {
    if (const auto* spawn = poko::mute::world_find(loop.world(), player_query.front())) {
      target_x = fx(spawn->position.x);
      target_z = fx(spawn->position.z);
    }
  }
  bool tracking = save.camera_tracking;

  poko::render::OrbitCamera camera;
  std::array<float, 16> view_proj{};

  bool running = true;
  bool pad_up = false;
  bool pad_down = false;
  bool pad_left = false;
  bool pad_right = false;
  bool pad_confirm = false;
  int frames = 0;

  // Every screen action is a string the JSON authored: the window only routes.
  const auto activate = [&](const std::string& handler) {
    if (handler == "quit") {
      running = false;
    } else if (handler == "go_library") {
      screen = AppScreen::Library;
    } else if (handler == "go_title") {
      screen = AppScreen::Title;
    } else if (handler == "go_settings") {
      settings_return = screen;
      screen = AppScreen::Settings;
    } else if (handler == "back") {
      screen = settings_return;
    } else if (handler == "select_arena" || handler == "start_match" ||
               handler == "again" || handler == "restart") {
      start_match();
      screen = AppScreen::Play;
    } else if (handler == "pause") {
      screen = AppScreen::Pause;
    } else if (handler == "resume") {
      screen = AppScreen::Play;
    } else if (handler == "toggle_track") {
      save.camera_tracking = !save.camera_tracking;
      tracking = save.camera_tracking;
      std::string save_error;
      (void)save_store.save(save, &save_error);
      refresh_text();
    } else if (handler == "cycle_difficulty") {
      save.difficulty = (save.difficulty + 1) % 3;
      std::string save_error;
      (void)save_store.save(save, &save_error);
      refresh_text();
    }
  };

  const auto edit_name = [&](bool backspace, std::string_view typed) {
    const std::string_view focus = screens.pass(ui_screen(screen)).focused_id();
    if (focus != "title.name" && focus != "settings.name") return;
    if (backspace) {
      if (!save.name.empty()) save.name.pop_back();
    } else if (!typed.empty() && save.name.size() < 16) {
      save.name.append(typed);
    }
    refresh_text();
  };

  std::uint64_t ticks = 0;
  double accumulator = 0.0;
  // R6: remote slots render from buffered SNAP poses at render rate.
  poko::render::RemotePoseInterpolator remote_poses;
  std::uint64_t remote_pose_tick = 0;
  // R7: previous feet positions give presentation-only walk speed.
  std::vector<std::array<float, 2>> remote_prev_positions;
  bool local_pose_have_prev = false;
  float local_prev_x = 0.0f;
  float local_prev_z = 0.0f;
  std::uint64_t previous = SDL_GetPerformanceCounter();
  const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());

  // SHL-15: the egui shell, composited on top of the 3D scene each frame.
  // Before this the window had no way to draw a single character.
#if defined(POKO_DEMO_WITH_SHELL)
  poko::shell::UiCompositor ui;
  PokoShell* shell = nullptr;
  bool ui_ready = show_shell &&
                  poko_shell_create(POKO_SHELL_ABI_VERSION, &shell) == POKO_SHELL_OK &&
                  shell != nullptr;
  if (!ui_ready) {
    std::fprintf(stderr, "demo window: UI shell unavailable (ABI %d)\n",
                 POKO_SHELL_ABI_VERSION);
  }
  int ui_pixel_w = 0;
  int ui_pixel_h = 0;
  float ui_ppp = 1.0f;
  bool ui_logged = false;

  // SHL-15: SDL events reach egui through the shell's queue. Coordinates stay
  // in logical points — egui lays out in points and the shell scales to
  // physical pixels on the way out.
  auto push_ui = [&](const PokoEvent& event) {
    if (ui_ready) {
      poko_shell_push_event(shell, &event);
    }
  };
#endif
  bool dragging = false;
  bool walk_forward = false;
  bool walk_back = false;
  bool walk_left = false;
  bool walk_right = false;
  bool walk_seen = false;

  while (running) {
    if (autoplay && screen == AppScreen::Title) {
      start_match();
      screen = AppScreen::Play;
    }
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      switch (event.type) {
        case SDL_EVENT_QUIT:
          running = false;
          break;
        case SDL_EVENT_KEY_DOWN:
          switch (event.key.key) {
            case SDLK_ESCAPE:
              switch (screen) {
                case AppScreen::Title:
                  running = false;
                  break;
                case AppScreen::Library:
                  screen = AppScreen::Title;
                  break;
                case AppScreen::Play:
                  screen = AppScreen::Pause;
                  break;
                case AppScreen::Pause:
                  screen = AppScreen::Play;
                  break;
                case AppScreen::Results:
                  screen = AppScreen::Title;
                  break;
                case AppScreen::Settings:
                  screen = settings_return;
                  break;
              }
              break;
            case SDLK_T:
              if (screen == AppScreen::Play) {
                tracking = !tracking;
                save.camera_tracking = tracking;
              }
              break;
            case SDLK_R:
              if (screen == AppScreen::Play) {
                yaw = fx(aim.yaw);
                pitch = fx(aim.pitch);
                distance = fx(aim.distance);
              }
              break;
            case SDLK_W:
              if (screen == AppScreen::Play) {
                walk_forward = true;
                walk_seen = true;
              }
              break;
            case SDLK_S:
              if (screen == AppScreen::Play) {
                walk_back = true;
                walk_seen = true;
              }
              break;
            case SDLK_A:
              if (screen == AppScreen::Play) {
                walk_left = true;
                walk_seen = true;
              }
              break;
            case SDLK_D:
              if (screen == AppScreen::Play) {
                walk_right = true;
                walk_seen = true;
              }
              break;
            case SDLK_UP:
              pad_up = true;
              break;
            case SDLK_DOWN:
              pad_down = true;
              break;
            case SDLK_LEFT:
              pad_left = true;
              break;
            case SDLK_RIGHT:
              pad_right = true;
              break;
            case SDLK_RETURN:
            case SDLK_KP_ENTER:
            case SDLK_SPACE:
              pad_confirm = true;
              break;
            case SDLK_BACKSPACE:
              edit_name(true, {});
              break;
            default:
              break;
          }
          break;
        case SDL_EVENT_KEY_UP:
          if (event.key.key == SDLK_W) walk_forward = false;
          if (event.key.key == SDLK_S) walk_back = false;
          if (event.key.key == SDLK_A) walk_left = false;
          if (event.key.key == SDLK_D) walk_right = false;
          if (event.key.key == SDLK_UP) pad_up = false;
          if (event.key.key == SDLK_DOWN) pad_down = false;
          if (event.key.key == SDLK_LEFT) pad_left = false;
          if (event.key.key == SDLK_RIGHT) pad_right = false;
          break;
        case SDL_EVENT_TEXT_INPUT:
          edit_name(false, event.text.text);
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (event.button.button == SDL_BUTTON_LEFT) {
            if (screen == AppScreen::Play) {
              const poko::render::PkuiEventOutput clicked =
                  screens.pass(poko::shell::ScreenId::PlayHud)
                      .pointer_click(event.button.x, event.button.y);
              if (clicked.activated) {
                activate(clicked.handler);
              } else {
                dragging = true;
                SDL_SetWindowRelativeMouseMode(window, true);
              }
            } else {
              const poko::render::PkuiEventOutput clicked =
                  screens.pass(ui_screen(screen)).pointer_click(event.button.x, event.button.y);
              if (clicked.activated) activate(clicked.handler);
            }
          }
          break;
        case SDL_EVENT_MOUSE_BUTTON_UP:
          if (event.button.button == SDL_BUTTON_LEFT) {
            dragging = false;
            SDL_SetWindowRelativeMouseMode(window, false);
          }
          break;
        case SDL_EVENT_MOUSE_MOTION:
          if (dragging) {
            yaw -= event.motion.xrel * 0.006f;
            pitch -= event.motion.yrel * 0.006f;
          } else {
            screens.pass(ui_screen(screen)).pointer_move(event.motion.x, event.motion.y);
          }
          break;
        case SDL_EVENT_MOUSE_WHEEL:
          if (screen == AppScreen::Play) distance *= std::exp(-event.wheel.y * 0.12f);
          break;
        default:
          break;
      }
    }
    // SHL-15: mirror the same events into egui's queue. Kept separate from the
    // camera handling above so neither path can shadow the other.
#if defined(POKO_DEMO_WITH_SHELL)
    if (ui_ready) {
      switch (event.type) {
        case SDL_EVENT_MOUSE_MOTION: {
          PokoEvent ui_event{};
          ui_event.kind = POKO_EVENT_MOTION;
          ui_event.x = event.motion.x;
          ui_event.y = event.motion.y;
          push_ui(ui_event);
          break;
        }
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
        case SDL_EVENT_MOUSE_BUTTON_UP: {
          PokoEvent ui_event{};
          ui_event.kind = POKO_EVENT_BUTTON;
          ui_event.x = event.button.x;
          ui_event.y = event.button.y;
          ui_event.button = event.button.button == SDL_BUTTON_LEFT ? 0 : 1;
          ui_event.pressed = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN ? 1 : 0;
          push_ui(ui_event);
          break;
        }
        case SDL_EVENT_MOUSE_WHEEL: {
          PokoEvent ui_event{};
          ui_event.kind = POKO_EVENT_WHEEL;
          ui_event.x = event.wheel.mouse_x;
          ui_event.y = event.wheel.mouse_y;
          ui_event.wheel_x = event.wheel.x;
          ui_event.wheel_y = event.wheel.y;
          push_ui(ui_event);
          break;
        }
        case SDL_EVENT_KEY_DOWN:
        case SDL_EVENT_KEY_UP: {
          PokoEvent ui_event{};
          ui_event.kind = POKO_EVENT_KEY;
          ui_event.key = static_cast<std::int32_t>(event.key.key);
          ui_event.pressed = event.type == SDL_EVENT_KEY_DOWN ? 1 : 0;
          push_ui(ui_event);
          break;
        }
        case SDL_EVENT_TEXT_INPUT: {
          PokoEvent ui_event{};
          ui_event.kind = POKO_EVENT_TEXT;
          const std::size_t len = std::min<std::size_t>(
              std::strlen(event.text.text), POKO_SHELL_EVENT_TEXT_MAX);
          std::memcpy(ui_event.text, event.text.text, len);
          ui_event.text_len = static_cast<std::uint32_t>(len);
          push_ui(ui_event);
          break;
        }
        default:
          break;
      }
    }
#endif
    if (!running) break;

    // D22-04a: drive the session from the render loop — one non-blocking
    // pump advances connect/sign-in/join, drains SNAP broadcasts and
    // recovers a dropped socket from its ticket. The local player pose then
    // feeds the client's own slot fields (30 Hz, rate-limited inside the
    // net client).
    net.pump();
    if (net.enabled()) {
      const poko::shell::net::SnapState& snap = net.snapshot();
      if (snap.slot_count() > 0 && snap.tick != remote_pose_tick) {
        std::vector<poko::render::RemotePose> poses(snap.slot_count());
        for (std::size_t i = 0; i < snap.slot_count(); ++i) {
          poses[i] = {static_cast<float>(snap.slot_x[i]),
                      static_cast<float>(snap.slot_z[i]),
                      static_cast<float>(snap.slot_yaw[i]) / 100.0f};
        }
        if (remote_poses.push(snap.tick, poses)) remote_pose_tick = snap.tick;
      }
    }
    if (screen == AppScreen::Play) {
      const auto local = player_query.empty() ? 0u : player_query.front();
      if (const auto* player = poko::mute::world_find(loop.world(), local)) {
        net.send_player_input(fx(player->position.x), fx(player->position.z),
                              fx(player->yaw));
      }
    }

    const std::uint64_t now = SDL_GetPerformanceCounter();
    double delta = static_cast<double>(now - previous) / frequency;
    previous = now;
    delta = std::min(delta, 0.25);
    remote_poses.advance(delta);
    accumulator += delta;
    int steps = 0;
    while (accumulator >= kTickSeconds && steps < 8) {
      if (walk_seen) {
        const int strafe = (walk_right ? 1 : 0) - (walk_left ? 1 : 0);
        const int forward = (walk_forward ? 1 : 0) - (walk_back ? 1 : 0);
        (void)loop.set_player_input(poko::math::Fixed::from_int(strafe),
                                    poko::math::Fixed::from_int(forward));
      }
      if (!loop.tick(&error).has_value()) {
        std::fprintf(stderr, "demo window: tick failed: %s\n", error.c_str());
        running = false;
        break;
      }
#if POKO_SOFT_BODY
      cloth->step(static_cast<float>(kTickSeconds), static_cast<float>(ticks) / 60.0f,
                  poko::math::Vec3f{0.25f, 0.0f, 1.0f}, 3.5f);
      cloth->body().collide_plane_y(0.03f);
#endif
      ++ticks;
      accumulator -= kTickSeconds;
      ++steps;

      if (screen == AppScreen::Play && match.outcome() == poko::shell::MatchOutcome::running) {
        double player_x = 0.0;
        double player_z = 0.0;
        for (const std::uint32_t handle : player_query) {
          if (handle == bot_handle) continue;
          if (const auto* entity = poko::mute::world_find(loop.world(), handle)) {
            player_x = static_cast<double>(fx(entity->position.x));
            player_z = static_cast<double>(fx(entity->position.z));
          }
          break;
        }
        double pad_x = 0.0;
        double pad_z = 0.0;
        const std::vector<std::uint32_t> pads = poko::mute::world_query(loop.world(), kGoalTag);
        if (!pads.empty()) {
          if (const auto* pad = poko::mute::world_find(loop.world(), pads.front())) {
            pad_x = static_cast<double>(fx(pad->position.x));
            pad_z = static_cast<double>(fx(pad->position.z));
          }
        }
        const bool hazard = std::sqrt(player_x * player_x + player_z * player_z) <=
                            match_config.hazard_radius;
        const poko::shell::MatchTickResult result =
            match.step(player_x, player_z, pad_x, pad_z, hazard);
        if (result.finished) {
          finish_match();
        }
        if (bot_handle != 0) {
          (void)loop.move_bot(
              bot_handle,
              poko::math::FixedVec3{fixed_from_double(match.bot_x()), poko::math::Fixed::zero(),
                                    fixed_from_double(match.bot_z())},
              fixed_from_double(match.bot_yaw()));
        }
      }
    }
    if (!running) break;

    // Keyboard focus for the current screen (mouse handled in the event poll),
    // then the HUD/menu text the screen should show this frame.
    {
      poko::studio::PadState pad;
      pad.up = pad_up;
      pad.down = pad_down;
      pad.left = pad_left;
      pad.right = pad_right;
      pad.confirm = pad_confirm;
      const poko::render::PkuiEventOutput focused_event =
          screens.pass(ui_screen(screen)).step_pad(pad);
      if (focused_event.activated) activate(focused_event.handler);
      pad_confirm = false;
      refresh_text();
    }

    if (tracking) {
      const auto player_handle = player_query.empty() ? 0u : player_query.front();
      if (const auto* player = poko::mute::world_find(loop.world(), player_handle)) {
        const float px = fx(player->position.x);
        const float pz = fx(player->position.z);
        const float follow = 1.0f - static_cast<float>(std::exp(-delta * 12.0));
        target_x += (px - target_x) * follow;
        target_z += (pz - target_z) * follow;
      }
    }

    aim.yaw = poko::math::Fixed::from_raw(static_cast<std::int32_t>(yaw * 65536.0f));
    aim.pitch = poko::math::Fixed::from_raw(static_cast<std::int32_t>(pitch * 65536.0f));
    aim.distance =
        poko::math::Fixed::from_raw(static_cast<std::int32_t>(distance * 65536.0f));
    aim.target = poko::math::FixedVec3{
        poko::math::Fixed::from_raw(static_cast<std::int32_t>(target_x * 65536.0f)),
        poko::math::Fixed::from_raw(kFollowHeightRaw),
        poko::math::Fixed::from_raw(static_cast<std::int32_t>(target_z * 65536.0f))};
    aim = poko::mute::camera_clamp_view(aim);
    yaw = fx(aim.yaw);
    pitch = fx(aim.pitch);
    distance = fx(aim.distance);
    (void)loop.set_camera_aim(aim);

    int draw_w = width;
    int draw_h = height;
    SDL_GetWindowSizeInPixels(window, &draw_w, &draw_h);
    const auto screen_px_w = static_cast<std::uint32_t>(std::max(draw_w, 1));
    const auto screen_px_h = static_cast<std::uint32_t>(std::max(draw_h, 1));
    const float screen_w = static_cast<float>(screen_px_w);
    const float screen_h = static_cast<float>(screen_px_h);

    camera.set_viewport(screen_px_w, screen_px_h);
    camera.set_aim(yaw, pitch, distance);
    camera.set_target(target_x, kFollowHeight, target_z);
    view_proj = camera.view_proj();

    if (renderer != nullptr) {
      SDL_SetRenderDrawColor(renderer, 18, 20, 28, 255);
      SDL_RenderClear(renderer);

      SDL_SetRenderDrawColor(renderer, 44, 50, 66, 255);
      const float gx = std::round(target_x * 4.0f) / 4.0f;
      const float gz = std::round(target_z * 4.0f) / 4.0f;
      for (int i = -8; i <= 8; ++i) {
        const float at = static_cast<float>(i) * 0.5f;
        draw_line(renderer, view_proj, screen_w, screen_h, gx + at, 0.0f, gz - 4.0f, gx + at,
                  0.0f, gz + 4.0f);
        draw_line(renderer, view_proj, screen_w, screen_h, gx - 4.0f, 0.0f, gz + at,
                  gx + 4.0f, 0.0f, gz + at);
      }
      SDL_SetRenderDrawColor(renderer, 92, 64, 64, 255);
      draw_line(renderer, view_proj, screen_w, screen_h, gx - 4.0f, 0.0f, gz, gx + 4.0f, 0.0f,
                gz);
      SDL_SetRenderDrawColor(renderer, 64, 92, 128, 255);
      draw_line(renderer, view_proj, screen_w, screen_h, gx, 0.0f, gz - 4.0f, gx, 0.0f,
                gz + 4.0f);
    }

    const std::array<float, 3> eye{
        target_x + distance * std::cos(pitch) * std::sin(yaw),
        distance * std::sin(pitch),
        target_z + distance * std::cos(pitch) * std::cos(yaw)};
    const std::array<float, 3> light = normalize3(
        {std::sin(yaw) * std::cos(pitch) * 0.55f, 0.90f,
         std::cos(yaw) * std::cos(pitch) * 0.55f});
    // D22-02: players join the scene list so the triangle depth sort keeps a
    // pillar in front of a player, and tint the shared character mesh per slot.
    std::vector<SceneMesh> frame_meshes = scene_meshes;
    std::vector<std::pair<float, float>> wireframe_players;
    std::size_t slot = 0;
    for (const std::uint32_t handle : poko::mute::world_query(loop.world(), kPlayerTag)) {
      const auto* entity = poko::mute::world_find(loop.world(), handle);
      const std::size_t player_slot = slot++;
      if (entity == nullptr) continue;
      if (player_mesh == nullptr) {
        wireframe_players.emplace_back(fx(entity->position.x), fx(entity->position.z));
        continue;
      }
      SceneMesh draw;
      draw.mesh = player_mesh;
      const float pw_x = fx(entity->position.x);
      const float pw_z = fx(entity->position.z);
      float local_speed = 0.0f;
      if (local_pose_have_prev && delta > 0.0) {
        local_speed = std::hypot(pw_x - local_prev_x, pw_z - local_prev_z) /
                      static_cast<float>(delta);
      }
      local_prev_x = pw_x;
      local_prev_z = pw_z;
      local_pose_have_prev = true;
      const auto local_pose = poko::animation::evaluate_procedural_pose(
          poko::animation::select_procedural_state(local_speed, false), local_speed,
          static_cast<double>(ticks) / 30.0);
      const float entity_yaw = fx(entity->yaw) + local_pose.yaw_sway;
      const float cos_yaw = std::cos(entity_yaw);
      const float sin_yaw = std::sin(entity_yaw);
      draw.rotation = {cos_yaw, 0.0f, sin_yaw, 0.0f, 1.0f, 0.0f, -sin_yaw, 0.0f, cos_yaw};
      draw.translation = {pw_x, local_pose.bob_meters, pw_z};
      // Poko.md: 5.25 studs tall, so the character stands 1.47 m in the arena.
      draw.scale = {kStudMeters, kStudMeters, kStudMeters};
      draw.color = slot_tint(player_slot);
      draw.bounding_radius = poko::resource::pokomesh_bounding_radius(*player_mesh);
      frame_meshes.push_back(std::move(draw));
    }

    // D22-04b/c: remote slots join the same mesh list, tinted per slot and
    // posed from the newest SNAP. The own slot renders from the local sim —
    // the snapshot version lags a frame behind it.
    if (net.enabled()) {
      const poko::shell::net::SnapState& snap = net.snapshot();
      const bool have_pose = remote_poses.buffered_snapshots() > 0;
      const std::size_t remote_count = have_pose ? remote_poses.slot_count() : snap.slot_count();
      for (std::size_t remote_slot = 0; remote_slot < remote_count;
           ++remote_slot) {
        if (net.own_slot() != 0 &&
            static_cast<std::uint32_t>(remote_slot) == net.own_slot() - 1) {
          continue;
        }
        const poko::render::RemotePose pose =
            have_pose ? remote_poses.sample(remote_slot)
                      : poko::render::RemotePose{
                            static_cast<float>(snap.slot_x[remote_slot]),
                            static_cast<float>(snap.slot_z[remote_slot]),
                            static_cast<float>(snap.slot_yaw[remote_slot]) / 100.0f};
        if (player_mesh == nullptr) {
          wireframe_players.emplace_back(pose.x / 100.0f, pose.z / 100.0f);
          continue;
        }
        SceneMesh remote;
        remote.mesh = player_mesh;
        const float rp_x = pose.x / 100.0f;
        const float rp_z = pose.z / 100.0f;
        if (remote_prev_positions.size() < remote_count) remote_prev_positions.resize(remote_count);
        float remote_speed = 0.0f;
        if (remote_slot < remote_prev_positions.size() && delta > 0.0) {
          remote_speed = std::hypot(rp_x - remote_prev_positions[remote_slot][0],
                                    rp_z - remote_prev_positions[remote_slot][1]) /
                         static_cast<float>(delta);
        }
        remote_prev_positions[remote_slot] = {rp_x, rp_z};
        const auto remote_pose = poko::animation::evaluate_procedural_pose(
            poko::animation::select_procedural_state(remote_speed, false), remote_speed,
            static_cast<double>(ticks) / 30.0 + 0.37 * static_cast<double>(remote_slot));
        const float remote_yaw = pose.yaw + remote_pose.yaw_sway;
        const float remote_cos = std::cos(remote_yaw);
        const float remote_sin = std::sin(remote_yaw);
        remote.rotation = {remote_cos, 0.0f, remote_sin, 0.0f, 1.0f, 0.0f,
                           -remote_sin, 0.0f, remote_cos};
        remote.translation = {rp_x, remote_pose.bob_meters, rp_z};
        remote.scale = {kStudMeters, kStudMeters, kStudMeters};
        remote.color = slot_tint(remote_slot);
        remote.bounding_radius = poko::resource::pokomesh_bounding_radius(*player_mesh);
        frame_meshes.push_back(std::move(remote));
      }
    }

#if defined(POKO_DEMO_VULKAN)
    if (vk_active) {
      // R1: VulkanScenePass draws and presents this frame's arena + players;
      // the swapchain recreation and device-loss policy lives in the session.
      const poko::render::V1FrameResult result =
          vk_scene->draw_frame(view_proj, eye, light, frame_meshes);
      (void)vk_scene->session.apply(result);
      if (vk_scene->session.lost()) {
        std::fprintf(stderr,
                     "demo window: Vulkan device lost; stopping the Vulkan scene path\n");
        running = false;
      }
    } else
#endif
    {
      draw_scene_meshes(renderer, view_proj, screen_w, screen_h, eye, light, frame_meshes);
#if POKO_SOFT_BODY
      if (show_cloth) draw_cloth(renderer, view_proj, screen_w, screen_h, *cloth);
#endif

      SDL_SetRenderDrawColor(renderer, 240, 206, 92, 255);
      for (const std::pair<float, float>& place : wireframe_players) {
        draw_box(renderer, view_proj, screen_w, screen_h, place.first, 0.0f, place.second, 0.15f,
                 0.62f);
      }

      SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
      draw_line(renderer, view_proj, screen_w, screen_h, target_x - 0.12f, 0.02f, target_z,
                target_x + 0.12f, 0.02f, target_z);
      draw_line(renderer, view_proj, screen_w, screen_h, target_x, 0.02f, target_z - 0.12f,
                target_x, 0.02f, target_z + 0.12f);
    }

    // RC-1: the product UI. Title/Library/Settings panels are opaque, so the
    // arena behind them is covered; Play keeps the scene visible and overlays
    // the HUD, and Pause/Results dim the running HUD under their scrim.
    // R1: the PKUI overlay is SDL-only; Vulkan mode draws the arena alone.
    if (renderer != nullptr) {
      int logical_w = 0;
      int logical_h = 0;
      SDL_GetWindowSize(window, &logical_w, &logical_h);
      screens.resize(std::max(logical_w, 1), std::max(logical_h, 1));
      const auto paint = [&](poko::shell::ScreenId shown) {
        const poko::render::UiRenderInputs ui_inputs =
            screens.inputs(shown, *regular_atlas, *strong_atlas);
        poko::render::UiDrawList ui_list;
        poko::render::tessellate_ui(ui_inputs, &ui_list);
        poko::render::draw_ui_list(renderer, regular_texture, strong_texture, ui_list);
      };
      if (screen == AppScreen::Pause || screen == AppScreen::Results) {
        paint(poko::shell::ScreenId::PlayHud);
      }
      paint(ui_screen(screen));
    }

    // SHL-15: the egui shell over the scene. Drawn last so the UI sits on top,
    // and before the capture read below so `--capture` includes it.
#if defined(POKO_DEMO_WITH_SHELL)
    if (renderer != nullptr && ui_ready && shell != nullptr) {
      int pixel_w = 0;
      int pixel_h = 0;
      SDL_GetWindowSizeInPixels(window, &pixel_w, &pixel_h);
      int logical_w = 0;
      int logical_h = 0;
      SDL_GetWindowSize(window, &logical_w, &logical_h);
      logical_w = std::max(logical_w, 1);
      logical_h = std::max(logical_h, 1);
      pixel_w = std::max(pixel_w, logical_w);
      pixel_h = std::max(pixel_h, logical_h);
      const float ppp =
          static_cast<float>(pixel_w) / static_cast<float>(logical_w);
      if (pixel_w != ui_pixel_w || pixel_h != ui_pixel_h || ppp != ui_ppp) {
        ui_pixel_w = pixel_w;
        ui_pixel_h = pixel_h;
        ui_ppp = ppp;
        poko_shell_set_dpi_scale(shell, ppp);
        PokoEvent resize_event{};
        resize_event.kind = POKO_EVENT_RESIZE;
        resize_event.width = static_cast<std::uint32_t>(logical_w);
        resize_event.height = static_cast<std::uint32_t>(logical_h);
        poko_shell_push_event(shell, &resize_event);
      }
      PokoFrameInfo frame_info{};
      if (poko_shell_frame(shell, delta, logical_w, logical_h, &frame_info) !=
          POKO_SHELL_OK) {
        if (!ui_logged) {
          std::fprintf(stderr, "demo window: first UI frame failed\n");
          ui_logged = true;
        }
      } else {
        ui.apply_texture_updates(renderer, shell);
        if (!ui.draw(renderer, shell) && !ui_logged) {
          std::fprintf(stderr, "demo window: UI textures missing on first draw\n");
          ui_logged = true;
        }
      }
    }
#endif

    ++frames;
    if (frames_left >= 0 && frames >= frames_left) {
      if (!capture_path.empty() && renderer != nullptr) {
        SDL_Surface* frame = SDL_RenderReadPixels(renderer, nullptr);
        if (frame != nullptr) {
          if (!write_frame(capture_path, frame)) {
            std::fprintf(stderr, "demo window: could not write %s\n", capture_path.c_str());
          }
          SDL_DestroySurface(frame);
        }
      }
      running = false;
    }

    if (renderer != nullptr) SDL_RenderPresent(renderer);
  }

  net.shutdown();

  const auto final_aim = loop.camera();
  std::printf("demo window: frames %d ticks %llu score %d tracking %s", frames,
              static_cast<unsigned long long>(ticks), loop.score(), tracking ? "on" : "off");
  if (final_aim.has_value()) {
    std::printf(" camera yaw %.3f pitch %.3f dist %.3f target %.2f %.2f", fx(final_aim->yaw),
                fx(final_aim->pitch), fx(final_aim->distance), fx(final_aim->target.x),
                fx(final_aim->target.z));
  }
  std::printf("%s%s\n", capture_path.empty() ? "" : " capture ",
              capture_path.empty() ? "" : capture_path.c_str());

  save.camera_tracking = tracking;
  {
    std::string save_error;
    if (!save_store.save(save, &save_error)) {
      std::fprintf(stderr, "demo window: save failed: %s\n", save_error.c_str());
    }
  }

#if defined(POKO_DEMO_WITH_SHELL)
  ui.reset();
  if (shell != nullptr) {
    poko_shell_destroy(shell);
  }
#endif
#if defined(POKO_DEMO_VULKAN)
  if (vk_scene.has_value()) {
    vk_scene->release();
    vk_scene.reset();
  }
#endif
  audio_output.close();
  SDL_DestroyRenderer(renderer);
  if (!vk_active) SDL_DestroyWindow(window);
  SDL_Quit();
  return frames > 0 ? 0 : 1;
}
