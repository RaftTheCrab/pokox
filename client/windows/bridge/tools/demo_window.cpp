// The arena demo in a real window: DemoLoop ticks at 60 Hz while the viewport
// camera tracks the player through the MUT-45 surface, with mouse orbit and
// wheel zoom on top of the track.
//
// The same tool draws the scene's PMES meshes (floor, pillar, goal pad) as
// shaded triangles through SDL's geometry renderer, so the arena the rule
// plays on is the arena on screen without pulling in the GPU renderer. The
// player has no mesh asset and stays a wireframe box.
//
//   pokox_demo_window [--frames N] [--capture out.bmp|out.png] [--size WxH]
//
// `--frames N` stops after N presented frames and, with `--capture`, writes the
// last frame as a BMP or PNG for evidence runs.

#include "poko/mute/stdlib_camera.hpp"
#include "poko/mute/stdlib_world.hpp"
#include "poko/physics/soft_body.hpp"
#include "poko/render/camera.hpp"
#include "poko/resource/pokomesh.hpp"
#include "poko/shell/demo_loop.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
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
};

std::array<float, 3> mesh_tint(const std::string& key) {
  if (key.find("goal_pad") != std::string::npos) return {0.34f, 0.80f, 0.74f};
  if (key.find("pillar") != std::string::npos) return {0.88f, 0.88f, 0.84f};
  if (key.find("arena_floor") != std::string::npos) return {0.62f, 0.65f, 0.72f};
  return {0.72f, 0.74f, 0.78f};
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
  for (const SceneMesh& scene_mesh : meshes) {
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

}  // namespace

int main(int argc, char** argv) {
  int frames_left = -1;
  std::string capture_path;
  int width = 1280;
  int height = 720;
  float view_yaw = std::numeric_limits<float>::quiet_NaN();
  float view_pitch = std::numeric_limits<float>::quiet_NaN();
  float view_distance = std::numeric_limits<float>::quiet_NaN();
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
    } else if (arg == "--yaw" && i + 1 < argc) {
      view_yaw = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--pitch" && i + 1 < argc) {
      view_pitch = static_cast<float>(std::atof(argv[++i]));
    } else if (arg == "--dist" && i + 1 < argc) {
      view_distance = static_cast<float>(std::atof(argv[++i]));
    } else {
      std::fprintf(stderr,
                   "usage: %s [--frames N] [--capture out.bmp|out.png] [--size WxH]"
                   " [--yaw R] [--pitch R] [--dist M]\n",
                   argv[0]);
      return 1;
    }
  }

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

  if (!SDL_Init(SDL_INIT_VIDEO)) {
    std::fprintf(stderr, "demo window: SDL video init failed: %s\n", SDL_GetError());
    return 1;
  }
  SDL_Window* window = SDL_CreateWindow("PokoX - arena demo (live camera track)", width,
                                        height, SDL_WINDOW_RESIZABLE);
  if (window == nullptr) {
    std::fprintf(stderr, "demo window: window failed: %s\n", SDL_GetError());
    SDL_Quit();
    return 1;
  }
  SDL_Renderer* renderer = SDL_CreateRenderer(window, nullptr);
  if (renderer != nullptr) (void)SDL_SetRenderVSync(renderer, 1);
  if (renderer == nullptr) {
    std::fprintf(stderr, "demo window: renderer failed: %s\n", SDL_GetError());
    SDL_DestroyWindow(window);
    SDL_Quit();
    return 1;
  }

  const auto script_aim = loop.camera();
  poko::mute::CameraView aim = script_aim.value_or(poko::mute::CameraView{});
  if (!script_aim.has_value()) {
    aim.yaw = poko::math::Fixed::from_raw(39322);
    aim.pitch = poko::math::Fixed::from_raw(22938);
    aim.distance = poko::math::Fixed::from_raw(157286);
  }
  float yaw = fx(aim.yaw);
  float pitch = fx(aim.pitch);
  float distance = fx(aim.distance);
  if (std::isfinite(view_yaw)) yaw = view_yaw;
  if (std::isfinite(view_pitch)) pitch = view_pitch;
  if (std::isfinite(view_distance)) distance = view_distance;
  float target_x = 0.0f;
  float target_z = 0.0f;
  bool tracking = true;

  const std::vector<std::uint32_t> player_query = poko::mute::world_query(loop.world(), kPlayerTag);

  poko::render::OrbitCamera camera;
  std::array<float, 16> view_proj{};

  bool running = true;
  int frames = 0;
  std::uint64_t ticks = 0;
  double accumulator = 0.0;
  std::uint64_t previous = SDL_GetPerformanceCounter();
  const double frequency = static_cast<double>(SDL_GetPerformanceFrequency());
  bool dragging = false;

  while (running) {
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      switch (event.type) {
        case SDL_EVENT_QUIT:
          running = false;
          break;
        case SDL_EVENT_KEY_DOWN:
          if (event.key.key == SDLK_ESCAPE) running = false;
          if (event.key.key == SDLK_T) tracking = !tracking;
          if (event.key.key == SDLK_R) {
            yaw = fx(aim.yaw);
            pitch = fx(aim.pitch);
            distance = fx(aim.distance);
          }
          break;
        case SDL_EVENT_MOUSE_BUTTON_DOWN:
          if (event.button.button == SDL_BUTTON_LEFT) {
            dragging = true;
            SDL_SetWindowRelativeMouseMode(window, true);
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
          }
          break;
        case SDL_EVENT_MOUSE_WHEEL:
          distance *= std::exp(-event.wheel.y * 0.12f);
          break;
        default:
          break;
      }
    }
    if (!running) break;

    const std::uint64_t now = SDL_GetPerformanceCounter();
    double delta = static_cast<double>(now - previous) / frequency;
    previous = now;
    delta = std::min(delta, 0.25);
    accumulator += delta;
    int steps = 0;
    while (accumulator >= kTickSeconds && steps < 8) {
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
    }
    if (!running) break;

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
        poko::math::Fixed::zero(),
        poko::math::Fixed::from_raw(static_cast<std::int32_t>(target_z * 65536.0f))};
    aim = poko::mute::camera_clamp_view(aim);
    yaw = fx(aim.yaw);
    pitch = fx(aim.pitch);
    distance = fx(aim.distance);
    (void)loop.set_camera_aim(aim);

    int draw_w = width;
    int draw_h = height;
    SDL_GetWindowSizeInPixels(window, &draw_w, &draw_h);
    const float screen_w = static_cast<float>(std::max(draw_w, 1));
    const float screen_h = static_cast<float>(std::max(draw_h, 1));

    camera.set_viewport(screen_w, screen_h);
    camera.set_aim(yaw, pitch, distance);
    camera.set_target(target_x, 0.0f, target_z);
    view_proj = camera.view_proj();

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

    const std::array<float, 3> eye{
        target_x + distance * std::cos(pitch) * std::sin(yaw),
        distance * std::sin(pitch),
        target_z + distance * std::cos(pitch) * std::cos(yaw)};
    const std::array<float, 3> light = normalize3(
        {std::sin(yaw) * std::cos(pitch) * 0.55f, 0.90f,
         std::cos(yaw) * std::cos(pitch) * 0.55f});
    draw_scene_meshes(renderer, view_proj, screen_w, screen_h, eye, light, scene_meshes);
#if POKO_SOFT_BODY
    draw_cloth(renderer, view_proj, screen_w, screen_h, *cloth);
#endif

    for (const std::uint32_t handle : poko::mute::world_query(loop.world(), kPlayerTag)) {
      const auto* entity = poko::mute::world_find(loop.world(), handle);
      if (entity == nullptr) continue;
      SDL_SetRenderDrawColor(renderer, 240, 206, 92, 255);
      draw_box(renderer, view_proj, screen_w, screen_h, fx(entity->position.x), 0.0f,
               fx(entity->position.z), 0.15f, 0.62f);
    }

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    draw_line(renderer, view_proj, screen_w, screen_h, target_x - 0.12f, 0.02f, target_z,
              target_x + 0.12f, 0.02f, target_z);
    draw_line(renderer, view_proj, screen_w, screen_h, target_x, 0.02f, target_z - 0.12f,
              target_x, 0.02f, target_z + 0.12f);

    SDL_SetRenderScale(renderer, 2.0f, 2.0f);
    SDL_SetRenderDrawColor(renderer, 230, 232, 238, 255);
    char hud[256];
    std::snprintf(hud, sizeof(hud), "tick %llu   score %d   frames %d   soft body %s",
                  static_cast<unsigned long long>(ticks), loop.score(), frames + 1,
                  poko::build::soft_body ? "on" : "off");
    SDL_RenderDebugText(renderer, 8.0f, 8.0f, hud);
    std::snprintf(hud, sizeof(hud), "track %s   target %+.2f %+.2f   yaw %.2f pitch %.2f dist %.2f",
                  tracking ? "on" : "off", target_x, target_z, yaw, pitch, distance);
    SDL_RenderDebugText(renderer, 8.0f, 20.0f, hud);
    SDL_SetRenderDrawColor(renderer, 150, 154, 168, 255);
    SDL_RenderDebugText(renderer, 8.0f, 32.0f, "drag: orbit   wheel: zoom   T: track   R: reset   ESC: quit");
    SDL_SetRenderScale(renderer, 1.0f, 1.0f);

    ++frames;
    if (frames_left >= 0 && frames >= frames_left) {
      if (!capture_path.empty()) {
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

    SDL_RenderPresent(renderer);
  }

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

  SDL_DestroyRenderer(renderer);
  SDL_DestroyWindow(window);
  SDL_Quit();
  return frames > 0 ? 0 : 1;
}
