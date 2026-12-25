#pragma once

namespace poko::render {

// R1: the v1 product renderer decision. VulkanScenePass is the product 3D
// renderer on Windows (with a GLES3 mirror on Android); SDL_RenderGeometry
// stays as the fallback when no GPU scene backend can be created.
enum class V1RendererBackend : unsigned char { vulkan_scene, sdl_geometry };

// Outcome of one GPU-backed frame attempt, reported by the backend adapter.
enum class V1FrameResult : unsigned char {
  presented,   // frame drawn and presented
  resized,     // swapchain was recreated; this frame was skipped
  skipped,     // window minimized/zero-size or back buffer unavailable
  device_lost  // device or swapchain is unusable; the caller must fall back
};

// Picks the backend a session starts on: VulkanScenePass when its device,
// swapchain and shaders are ready; otherwise the SDL 2D path.
[[nodiscard]] V1RendererBackend choose_v1_renderer(bool vulkan_ready,
                                                   bool sdl_fallback_available) noexcept;

// Device-loss policy: once the GPU scene backend loses its device the session
// switches to the SDL 2D path for the rest of the session (no crash, no
// per-frame retry loop). Pure state machine, CPU-testable.
class V1RendererSession {
 public:
  V1RendererSession(V1RendererBackend start, bool sdl_fallback_available) noexcept;

  [[nodiscard]] V1RendererBackend backend() const noexcept { return backend_; }
  [[nodiscard]] bool sdl_fallback_available() const noexcept { return sdl_fallback_available_; }
  [[nodiscard]] bool fell_back() const noexcept { return fell_back_; }
  [[nodiscard]] bool lost() const noexcept { return lost_; }

  // Returns true when the frame reached the screen.
  bool apply(V1FrameResult result) noexcept;

 private:
  V1RendererBackend backend_;
  bool sdl_fallback_available_;
  bool fell_back_ = false;
  bool lost_ = false;
};

}  // namespace poko::render
