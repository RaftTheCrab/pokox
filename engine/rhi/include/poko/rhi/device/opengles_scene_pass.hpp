#pragma once
#include "poko/rhi/device/opengles_clear_renderer.hpp"
#include "poko/rhi/device/render_error.hpp"
#include "poko/rhi/scene_lights.hpp"
#include "poko/rhi/scene_pass_types.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>

namespace poko::rhi {
// R1: Android OpenGL ES 3 scene pass — the GLES mirror of VulkanScenePass:
// instanced, depth-tested meshes under one uniform set of up to four
// directional lights plus ambient, an optional 1024^2 depth shadow map cast
// by the first light with 3x3 PCF, and a base-colour texture sampled with
// the PMES v3 UVs. The GLSL ES 3.00 shaders are embedded in the source (the
// Android build has no offline shader compiler); they compute the same
// lighting, normal matrix and shadow PCF as engine/render/shaders/scene_mesh.*.
//
// Operates on whatever OpenGL ES 3.x context is current on the calling
// thread: initialize() and every draw run with the context current (the JNI
// bridge's EGL surface path does this on its render thread). CPU-side inputs
// are copied by the setters and uploaded to GL on the next draw, so setters
// never need the context. On a non-Android host build every call is a stub
// returning unsupported_window_system / not_initialized, like
// OpenGLClearESRenderer, so the header compiles in host tests.
//
// Matrices use the same Vulkan [0, 1] depth convention as VulkanScenePass
// (OrbitCamera::view_proj, compute_shadow_camera); the pass converts clip z
// to the GL [-1, 1] range internally (poko/rhi/gl_clip.hpp).
class OpenGLESScenePass final {
 public:
  struct Impl;  // opaque; public so source-local helpers can name the type
  OpenGLESScenePass() noexcept;
  ~OpenGLESScenePass();
  OpenGLESScenePass(const OpenGLESScenePass&) = delete;
  OpenGLESScenePass& operator=(const OpenGLESScenePass&) = delete;

  // Compiles the programs and creates the GL objects. Idempotent: after a
  // successful initialize() later calls return none. Requires a current
  // OpenGL ES 3.x context. On failure no partial resources are left behind
  // and last_error() describes the compile/link log.
  [[nodiscard]] RenderError initialize() noexcept;
  [[nodiscard]] bool initialized() const noexcept;
  // Compile/link log of the last failed initialize(); empty after success.
  [[nodiscard]] const std::string& last_error() const noexcept;

  // Same contract as VulkanScenePass::set_mesh: counts and indices are
  // validated before any read; empty or invalid input clears that mesh.
  void set_mesh(std::uint32_t mesh_id, const MeshVertex* vertices,
                std::size_t vertex_count, const std::uint32_t* indices,
                std::size_t index_count);
  void set_instances(const std::array<float, 16>* matrices, std::size_t count);
  void set_view_proj(const float* mat16) noexcept;
  [[nodiscard]] bool set_light_direction(float x, float y, float z) noexcept;
  [[nodiscard]] bool set_lights(std::span<const SceneLight> lights, float ambient) noexcept;
  [[nodiscard]] bool set_shadow(float dx, float dy, float dz, float cx, float cy, float cz,
                                float radius) noexcept;
  void clear_shadow() noexcept;
  // Same validation as VulkanScenePass::set_texture, then RGBA8 mips are
  // packed and uploaded as a GL texture on the next draw. BC7 needs
  // GL_EXT_texture_compression_bptc, which is not core ES 3.0, so bc7_*
  // is rejected here (keeps the previous texture). Invalid input keeps the
  // previous texture.
  [[nodiscard]] bool set_texture(const SceneTextureDesc& texture) noexcept;
  void clear_texture() noexcept;

  // Draws into the currently bound default framebuffer of the current
  // context: clears colour + depth to clear_color, renders the shadow map
  // when enabled, then every batch. Does not swap; the caller presents
  // (eglSwapBuffers). Unknown or empty mesh ids fail the frame closed.
  [[nodiscard]] RenderError draw(std::uint32_t width, std::uint32_t height,
                                 const std::array<float, 4>& clear_color,
                                 std::span<const SceneBatch> batches) noexcept;
  // Mirror of VulkanScenePass::draw_and_present over the renderer's EGL
  // surface: draws at the renderer's size, then swaps via renderer.present().
  // The pass' GL objects belong to the renderer's context.
  [[nodiscard]] RenderError draw_and_present(OpenGLClearESRenderer& renderer,
                                             const std::array<float, 4>& clear_color,
                                             std::span<const SceneBatch> batches) noexcept;

  // Releases the GL objects. Requires the creating context to still be
  // current. The destructor never touches GL, so a pass whose context was
  // torn down (Android surface loss) can simply be destroyed.
  void shutdown() noexcept;

 private:
  Impl* impl_ = nullptr;
};
}  // namespace poko::rhi
