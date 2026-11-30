// The arena demo in a real window: DemoLoop ticks at 60 Hz while the viewport
// camera tracks the player through the MUT-45 surface, with mouse orbit and
// wheel zoom on top of the track.
//
// Debug overlay only: a wireframe draw through poko::render::OrbitCamera keeps
// the tool free of the GPU renderer, so it builds wherever SDL3 does.
//
//   pokox_demo_window [--frames N] [--capture out.bmp] [--size WxH]
//
// `--frames N` stops after N presented frames and, with `--capture`, writes the
// last frame as a BMP for evidence runs.

#include "poko/mute/stdlib_camera.hpp"
#include "poko/mute/stdlib_world.hpp"
#include "poko/render/camera.hpp"
#include "poko/shell/demo_loop.hpp"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <string_view>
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

}  // namespace

int main(int argc, char** argv) {
  int frames_left = -1;
  std::string capture_path;
  int width = 1280;
  int height = 720;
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
    } else {
      std::fprintf(stderr, "usage: %s [--frames N] [--capture out.bmp] [--size WxH]\n",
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

    for (const std::uint32_t handle : poko::mute::world_query(loop.world(), 0)) {
      const auto* entity = poko::mute::world_find(loop.world(), handle);
      if (entity == nullptr) continue;
      const float x = fx(entity->position.x);
      const float z = fx(entity->position.z);
      const float half = (entity->tag_mask & kPlayerTag) != 0   ? 0.15f
                         : (entity->tag_mask & kPillarTag) != 0 ? 0.22f
                         : (entity->tag_mask & kGoalTag) != 0   ? 0.75f
                                                                : 0.3f;
      const float top = (entity->tag_mask & kPlayerTag) != 0   ? 0.62f
                        : (entity->tag_mask & kPillarTag) != 0 ? 1.4f
                        : (entity->tag_mask & kGoalTag) != 0   ? 0.06f
                                                               : 0.45f;
      if ((entity->tag_mask & kPlayerTag) != 0) {
        SDL_SetRenderDrawColor(renderer, 240, 206, 92, 255);
      } else if ((entity->tag_mask & kPillarTag) != 0) {
        SDL_SetRenderDrawColor(renderer, 226, 118, 96, 255);
      } else if ((entity->tag_mask & kGoalTag) != 0) {
        SDL_SetRenderDrawColor(renderer, 96, 214, 200, 255);
      } else if ((entity->tag_mask & kStaticTag) != 0) {
        SDL_SetRenderDrawColor(renderer, 150, 156, 172, 255);
      } else {
        SDL_SetRenderDrawColor(renderer, 120, 124, 138, 255);
      }
      draw_box(renderer, view_proj, screen_w, screen_h, x, 0.0f, z, half, top);
    }

    SDL_SetRenderDrawColor(renderer, 255, 255, 255, 255);
    draw_line(renderer, view_proj, screen_w, screen_h, target_x - 0.12f, 0.02f, target_z,
              target_x + 0.12f, 0.02f, target_z);
    draw_line(renderer, view_proj, screen_w, screen_h, target_x, 0.02f, target_z - 0.12f,
              target_x, 0.02f, target_z + 0.12f);

    SDL_SetRenderScale(renderer, 2.0f, 2.0f);
    SDL_SetRenderDrawColor(renderer, 230, 232, 238, 255);
    char hud[256];
    std::snprintf(hud, sizeof(hud), "tick %llu   score %d   frames %d",
                  static_cast<unsigned long long>(ticks), loop.score(), frames + 1);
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
          if (!write_bmp(capture_path, frame)) {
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
