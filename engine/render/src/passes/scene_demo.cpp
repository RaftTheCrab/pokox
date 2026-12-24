// P4 D4: scene demo — loads a .pkx scene document, builds the world, converts
// fixed-point transforms at the render boundary, batches, and draws instanced
// lit meshes through the frame graph (cube_demo.cpp pattern). The scene
// builder is the only fixed-point-to-float conversion point.
#include "poko/platform/window/sdl_platform.hpp"
#include "poko/render/framegraph/frame_graph.hpp"
#include "poko/render/scene_render_builder.hpp"
#include "poko/rhi/debug/vulkan_diagnostics.hpp"
#include "poko/rhi/device/vulkan_clear_renderer.hpp"
#include "poko/rhi/device/vulkan_scene_pass.hpp"
#include "poko/rhi/directional_light.hpp"
#include "poko/foundation/config.hpp"
#include "poko/foundation/config_logging.hpp"
#include "poko/resource/pokomesh.hpp"
#include "poko/render/camera.hpp"
#include "poko/scene/scene.hpp"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <charconv>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <exception>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <unordered_map>
#include <vector>

#ifndef POKO_SCENE_VERTEX_SPV
#define POKO_SCENE_VERTEX_SPV ""
#endif
#ifndef POKO_MESH_FRAGMENT_SPV
#define POKO_MESH_FRAGMENT_SPV ""
#endif

namespace {

// Largest distance from the mesh-local origin: the bounding radius the culling
// step uses at unit scale (the loader has no mesh metadata of its own).
float mesh_radius(const poko::resource::PokoMesh& mesh) {
  float radius = 0.0f;
  for (const auto& vertex : mesh.vertices) {
    const float length_sq = vertex.position[0] * vertex.position[0] +
                            vertex.position[1] * vertex.position[1] +
                            vertex.position[2] * vertex.position[2];
    radius = std::max(radius, std::sqrt(length_sq));
  }
  return radius;
}

}  // namespace

int main(int argc, char** argv) {
  using namespace poko;
  std::string vertex, fragment, config_path, scene_path, mesh_dir;
  std::uint32_t limit = 0;
  bool golden_view = false;
  rhi::ClearConfig config{};
  rhi::DirectionalLight light;
  config::Overrides overrides;
  config.enable_depth = true;
  for (int i = 1; i < argc; ++i) {
    const std::string_view arg{argv[i]};
    if (arg == "--golden-view") { golden_view = true; continue; }
    if (arg == "--scene" && i + 1 < argc) { scene_path = argv[++i]; continue; }
    if (arg == "--mesh-dir" && i + 1 < argc) { mesh_dir = argv[++i]; continue; }
    if (arg == "--light" && i + 3 < argc) {
      float value[3]{};
      bool valid = true;
      for (auto& component : value) {
        const std::string_view text{argv[++i]};
        const auto result = std::from_chars(text.data(), text.data() + text.size(), component);
        valid = valid && result.ec == std::errc{} && result.ptr == text.data() + text.size();
      }
      if (valid && light.set_direction(value[0], value[1], value[2])) continue;
      std::fputs("--light requires three finite components and a nonzero direction.\n", stderr);
      return 2;
    }
    if (arg == "--no-validation") { overrides.validation = false; overrides.validation_set = true; continue; }
    if (arg == "--adapter" && i + 1 < argc) {
      const std::string_view value{argv[++i]};
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), overrides.adapter_id);
      if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size()) { overrides.adapter_set = true; continue; }
    }
    if (arg == "--config" && i + 1 < argc) { config_path = argv[++i]; continue; }
    if (arg == "--vertex" && i + 1 < argc) { vertex = argv[++i]; continue; }
    if (arg == "--fragment" && i + 1 < argc) { fragment = argv[++i]; continue; }
    if (arg == "--frames" && i + 1 < argc) {
      const std::string_view value{argv[++i]};
      const auto parsed = std::from_chars(value.data(), value.data() + value.size(), limit);
      if (parsed.ec == std::errc{} && parsed.ptr == value.data() + value.size() && limit) continue;
    }
    std::fprintf(stderr, "Usage: pokox_scene --scene file.pkx --mesh-dir dir --vertex file.spv --fragment file.spv [--frames positive-integer] [--adapter index] [--no-validation] [--config file.cbor] [--light x y z] [--golden-view]\n");
    return 2;
  }
  if (scene_path.empty() || mesh_dir.empty()) {
    std::fputs("--scene and --mesh-dir are required.\n", stderr);
    return 2;
  }
  if (vertex.empty()) vertex = POKO_SCENE_VERTEX_SPV;
  if (fragment.empty()) fragment = POKO_MESH_FRAGMENT_SPV;
  if (vertex.empty() || fragment.empty()) {
    std::fputs("Both --vertex and --fragment SPIR-V paths are required.\n", stderr);
    return 2;
  }

  const auto document = scene::load_file(scene_path);
  if (document.error) {
    std::fprintf(stderr, "Scene load failed: %s (%s)\n",
                 document.detail.c_str(), document.error.message().c_str());
    return 2;
  }
  const auto loaded = config::resolve(config_path, overrides);
  if (loaded.error) {
    std::fprintf(stderr, "Config load failed: %s (%s)\n",
                 loaded.detail.c_str(), loaded.error.message().c_str());
    return 2;
  }
  for (const auto& key : loaded.unknown_keys)
    std::fprintf(stderr, "config: unknown key ignored: %s\n", key.c_str());
  const auto& settings = loaded.config;
  config.enable_validation = settings.validation;
  config.adapter_id = settings.adapter_id;
  config::LogGuard log_guard{settings};

  scene::AssetTable assets;
  scene::BuiltWorld built = scene::World::build(document.document, assets);
  if (built.error) {
    std::fprintf(stderr, "Scene build failed: %s (%s)\n",
                 built.detail.c_str(), built.error.message().c_str());
    return 2;
  }
  if (built.world.entity_count() == 0) {
    std::fputs("Scene has no entities.\n", stderr);
    return 2;
  }

  // Load every referenced asset key's PMES once; mesh radii feed the builder.
  std::vector<resource::PokoMesh> meshes;
  std::unordered_map<std::string, std::size_t> mesh_by_key;
  for (std::size_t i = 0; i < built.world.entity_count(); ++i) {
    const auto& view = built.world.at(i);
    if (!view.mesh.valid()) continue;
    const std::string key{assets.key(view.mesh)};
    if (mesh_by_key.contains(key)) continue;
    const auto path = (std::filesystem::path{mesh_dir} / (key + ".pmes")).string();
    std::string mesh_error;
    auto mesh = resource::load_pokomesh(path, &mesh_error);
    if (!mesh) {
      std::fprintf(stderr, "PMES load failed for key '%s': %s\n", key.c_str(), mesh_error.c_str());
      return 2;
    }
    mesh_by_key.emplace(std::move(key), meshes.size());
    meshes.push_back(std::move(*mesh));
  }

  const render::SceneRenderBuild build = render::build_scene_render_items(
      built.world, assets,
      [&](std::string_view key) -> std::optional<float> {
        const auto found = mesh_by_key.find(std::string{key});
        if (found == mesh_by_key.end()) return std::nullopt;
        return mesh_radius(meshes[found->second]);
      });

  platform::SdlPlatform window;
  rhi::VulkanDiagnostics diagnostics;
  rhi::VulkanClearRenderer renderer;
  std::uint32_t submitted = 0;
  int code = 0;
  try {
    // This scope releases the pipeline before the renderer and window.
    rhi::VulkanScenePass pass{vertex, fragment, diagnostics};
    const auto& initial_light = light.data();
    if (!pass.set_light_direction(initial_light[0], initial_light[1], initial_light[2])) return 2;
    for (const render::SceneMeshUpload& upload : build.uploads) {
      const resource::PokoMesh& mesh = meshes[mesh_by_key.at(upload.asset_key)];
      std::vector<rhi::MeshVertex> verts(mesh.vertices.size());
      for (std::size_t i = 0; i < mesh.vertices.size(); ++i)
        std::memcpy(verts[i].position, mesh.vertices[i].position, sizeof(verts[i].position)),
        std::memcpy(verts[i].normal, mesh.vertices[i].normal, sizeof(verts[i].normal));
      pass.set_mesh(upload.mesh_id, verts.data(), verts.size(), mesh.indices.data(),
                    mesh.indices.size());
      std::printf("Uploaded mesh '%s': %zu vertices, %zu indices.\n",
                  upload.asset_key.c_str(), verts.size(), mesh.indices.size());
    }
    if (window.initialize() != platform::PlatformError::none ||
        window.create_window({"PokoX - Vulkan scene", settings.window_width, settings.window_height,
                              platform::WindowGraphicsApi::vulkan}) != platform::PlatformError::none) {
      std::fprintf(stderr, "SDL setup failed: %s\n", SDL_GetError()); return 1;
    }
    if (diagnostics.start() != rhi::DiagnosticsError::none) {
      std::fputs("Could not acquire graphics diagnostics.\n", stderr); return 1;
    }
    config.defer_failed_cleanup = true;
    const auto initial = renderer.initialize(window, config);
    if (initial != rhi::RenderError::none || diagnostics.messages().errors) {
      std::fprintf(stderr, "Vulkan setup failed (stage %u).\n", static_cast<unsigned>(initial)); return 1;
    }
    render::FrameGraph graph;
    rhi::RenderError frame_result = rhi::RenderError::not_initialized;
    render::OrbitCamera camera;
    if (golden_view) camera.zoom(-6.f);  // deterministic full-scene composition
    camera.set_viewport(settings.window_width, settings.window_height);
    platform::WindowSize actual_size{};
    if (window.get_window_size(actual_size) == platform::PlatformError::none)
      camera.set_viewport(actual_size.pixel_width, actual_size.pixel_height);
    std::array<render::FrustumPlane, 6> frustum;
    std::vector<rhi::SceneBatch> batches;
    const auto added = graph.add_pass({"forward scene", {},
        {"swapchain color", "depth"}, {},
        [&] {
          // Per-frame build: batcher items from the fixed-point world, then the
          // instanced draws. The camera VP drives both culling and the shader.
          const auto vp = camera.view_proj();
          frustum = render::extract_frustum_planes(vp);
          render::MeshBatchOutput batched;
          render::build_instanced_mesh_batches(build.items, frustum, batched);
          pass.set_view_proj(vp.data());
          pass.set_instances(batched.instance_matrices.data(),
                             batched.instance_matrices.size());
          batches.clear();
          batches.reserve(batched.batches.size());
          for (const render::InstancedMeshBatch& batch : batched.batches)
            batches.push_back({batch.mesh_id, batch.instance_offset, batch.instance_count});
          frame_result = pass.draw_and_present(renderer, batches);
        }});
    if (added != render::FrameGraphError::none || graph.compile().error != render::FrameGraphError::none) {
      std::fputs("Could not compile scene frame graph.\n", stderr); return 1;
    }
    std::puts(golden_view ? "Vulkan scene: fixed golden view. Close to exit." :
              "Vulkan scene: left-drag orbits; arrow keys rotate the world-space light. Close to exit.");
    auto previous = std::chrono::steady_clock::now();
    bool running = true;
    while (running) {
      const auto tick = std::chrono::steady_clock::now();
      platform::Event event;
      while (window.poll_event(event)) {
        if (event.type == platform::EventType::quit_requested ||
            event.type == platform::EventType::window_close_requested) running = false;
        if (event.type == platform::EventType::window_resized)
          camera.set_viewport(event.size.pixel_width, event.size.pixel_height);
        if (!golden_view && event.type == platform::EventType::mouse_motion)
          camera.orbit(event.dx * 0.01f, -event.dy * 0.01f);
        if (!golden_view && event.type == platform::EventType::mouse_wheel)
          camera.zoom(event.wheel);
      }
      if (!running) break;
      const float elapsed = std::min(0.1f, std::chrono::duration<float>(tick - previous).count());
      previous = tick;
      const bool* keys = SDL_GetKeyboardState(nullptr);
      const int turn = static_cast<int>(keys[SDL_SCANCODE_RIGHT]) - static_cast<int>(keys[SDL_SCANCODE_LEFT]);
      if (!golden_view && turn != 0) {
        const auto direction = light.data();
        const float angle = static_cast<float>(turn) * elapsed * 1.5f;
        const float x = direction[0] * std::cos(angle) + direction[2] * std::sin(angle);
        const float z = -direction[0] * std::sin(angle) + direction[2] * std::cos(angle);
        if (!light.set_direction(x, direction[1], z) || !pass.set_light_direction(x, direction[1], z)) {
          std::fputs("Invalid light direction.\n", stderr); code = 1; break;
        }
      }
      if (diagnostics.messages().errors) { code = 1; break; }
      const auto executed = graph.execute();
      if (executed.error != render::FrameGraphError::none || executed.completed != 1 ||
          diagnostics.messages().errors) { code = 1; break; }
      if (frame_result == rhi::RenderError::not_drawable) { SDL_Delay(20); continue; }
      if (frame_result == rhi::RenderError::resize_attempted) continue;
      if (frame_result != rhi::RenderError::none) {
        std::fprintf(stderr, "Scene draw failed (stage %u).\n", static_cast<unsigned>(frame_result)); code = 1; break;
      }
      if (submitted != UINT32_MAX) ++submitted;
      if (limit && submitted >= limit) break;
      const auto spent = std::chrono::steady_clock::now() - tick;
      constexpr auto budget = std::chrono::milliseconds(16);
      if (spent < budget)
        SDL_Delay(static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(budget - spent).count()));
    }
  } catch (const std::exception& error) {
    std::fprintf(stderr, "Scene setup failed: %s\n", error.what()); code = 1;
  } catch (...) {
    std::fputs("Scene setup failed with an unknown error.\n", stderr); code = 1;
  }
  if (!renderer.shutdown_checked()) { std::fputs("Vulkan cleanup failed.\n", stderr); code = 1; }
  diagnostics.stop(); window.shutdown();
  const auto messages = diagnostics.messages();
  if (messages.errors) code = 1;
  if (!code && limit && submitted < limit) code = 2;
  std::printf("POKO_SCENE_RESULT submitted=%u entities=%zu uploads=%zu validation_requested=%s graphics_errors=%llu graphics_warnings=%llu\n",
    submitted, built.world.entity_count(), build.uploads.size(),
    config.enable_validation ? "true" : "false",
    static_cast<unsigned long long>(messages.errors),
    static_cast<unsigned long long>(messages.warnings));
  return code;
}
