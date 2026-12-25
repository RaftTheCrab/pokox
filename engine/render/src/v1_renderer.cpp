#include "poko/render/v1_renderer.hpp"

namespace poko::render {

V1RendererBackend choose_v1_renderer(bool vulkan_ready,
                                     bool sdl_fallback_available) noexcept {
  (void)sdl_fallback_available;
  return vulkan_ready ? V1RendererBackend::vulkan_scene : V1RendererBackend::sdl_geometry;
}

V1RendererSession::V1RendererSession(V1RendererBackend start,
                                     bool sdl_fallback_available) noexcept
    : backend_(start), sdl_fallback_available_(sdl_fallback_available) {}

bool V1RendererSession::apply(V1FrameResult result) noexcept {
  if (result == V1FrameResult::presented) return true;
  if (result == V1FrameResult::device_lost) {
    lost_ = true;
    if (backend_ == V1RendererBackend::vulkan_scene && sdl_fallback_available_) {
      backend_ = V1RendererBackend::sdl_geometry;
      fell_back_ = true;
    }
    return false;
  }
  // resized / skipped: nothing was presented this frame; stay on the backend.
  return false;
}

}  // namespace poko::render
