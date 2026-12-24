#pragma once
#include "poko/rhi/device/render_error.hpp"
#include <array>
#include <memory>
namespace poko::platform { class SdlPlatform; }
namespace poko::rhi {
// Desktop-only experimental Diligent GL seed. Main thread; platform/window
// must outlive this renderer. Linux owns an SDL GLX context; Windows uses WGL
// owned by Diligent. The caller must configure SDL GL attributes before window
// creation on Linux. Desktop resize is experimental; no device-loss recovery.
class OpenGLClearRenderer final {
 public:
  OpenGLClearRenderer() noexcept;
  ~OpenGLClearRenderer();
  OpenGLClearRenderer(const OpenGLClearRenderer&) = delete;
  OpenGLClearRenderer& operator=(const OpenGLClearRenderer&) = delete;
  [[nodiscard]] RenderError initialize(platform::SdlPlatform&, bool validation = true) noexcept;
  // resize_attempted submits no frame; check graphics diagnostics before the
  // next call. A failed resize is sticky until shutdown.
  [[nodiscard]] RenderError clear_and_present(const std::array<float,4>&) noexcept;
  // False signals incomplete/uncertain cleanup. Keep the window alive; context
  // destruction failures may be retried, but an idle/unbind error is sticky.
  [[nodiscard]] bool shutdown() noexcept;
  // Raw results of the last initialize() color check, kept even when the check
  // refused the framebuffer. Diagnostic data only: a true framebuffer_srgb does
  // not prove delivered pixels match the Vulkan path, and a legacy WGL pixel
  // format can still report unknown here.
  struct ColorProbe {
    bool swapchain_srgb = false;    // Diligent described an RGBA8 sRGB swapchain
    bool queried = false;           // the attachment query ran and returned no error
    bool framebuffer_srgb = false;  // default framebuffer reports SRGB encoding
    bool missing_procedure = false; // a required GL entry point was unusable
    unsigned gl_error = 0;          // GL error seen before or during the query
    int encoding = 0;               // raw attachment encoding, valid when queried
  };
  [[nodiscard]] ColorProbe color_probe() const noexcept;
 private:
  struct Impl;
  ColorProbe probe_{};
  std::unique_ptr<Impl> impl_;
};
} // namespace poko::rhi
