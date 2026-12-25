#include "poko/platform/window/sdl_platform.hpp"

#include <SDL3/SDL.h>

#include <climits>
#include <string>

namespace poko::platform {

SdlPlatform::~SdlPlatform() { shutdown(); }

PlatformError SdlPlatform::initialize() noexcept {
  if (initialized_) return PlatformError::already_initialized;
  if (!SDL_InitSubSystem(SDL_INIT_VIDEO)) return PlatformError::platform_failure;
  initialized_ = true;
  return PlatformError::none;
}

void SdlPlatform::shutdown() noexcept {
  destroy_window();
  if (initialized_) {
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
    initialized_ = false;
  }
}

PlatformError SdlPlatform::create_window(const WindowConfig& config) noexcept {
  if (!initialized_) return PlatformError::not_initialized;
  if (window_) return PlatformError::window_exists;
  if (config.width == 0 || config.height == 0 || config.width > INT_MAX ||
      config.height > INT_MAX || config.title.find('\0') != std::string_view::npos) {
    return PlatformError::invalid_window_config;
  }
  SDL_WindowFlags flags = SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
  switch (config.graphics_api) {
    case WindowGraphicsApi::none: break;
    case WindowGraphicsApi::vulkan: flags |= SDL_WINDOW_VULKAN; break;
    case WindowGraphicsApi::opengl:
      // Diligent's Windows WGL path sets the pixel format itself; SDL must not
      // set it first. Linux GLX instead needs an SDL OpenGL-capable window.
#if !defined(_WIN32)
      flags |= SDL_WINDOW_OPENGL;
#endif
      break;
    default: return PlatformError::invalid_window_config;
  }
  try {
    // string_view is not necessarily NUL-terminated; SDL copies this title.
    const std::string title(config.title);
    window_ = SDL_CreateWindow(title.c_str(), static_cast<int>(config.width),
                               static_cast<int>(config.height),
                               flags);
  } catch (...) {
    return PlatformError::platform_failure;
  }
  if (window_) {
    graphics_api_ = config.graphics_api;
    last_resize_ = {};
    has_last_resize_ = false;
    pending_resize_ = false;
  }
  return window_ ? PlatformError::none : PlatformError::platform_failure;
}

void SdlPlatform::destroy_window() noexcept {
  if (window_) {
    SDL_DestroyWindow(window_);
    window_ = nullptr;
    graphics_api_ = WindowGraphicsApi::none;
    last_resize_ = {};
    has_last_resize_ = false;
    pending_resize_ = false;
  }
}

PlatformError SdlPlatform::get_window_size(WindowSize& size) noexcept {
  if (!initialized_) return PlatformError::not_initialized;
  if (!window_) return PlatformError::window_not_created;
  int w = 0, h = 0, pw = 0, ph = 0;
  if (!SDL_GetWindowSize(window_, &w, &h) || !SDL_GetWindowSizeInPixels(window_, &pw, &ph)) {
    return PlatformError::platform_failure;
  }
  const auto nonnegative = [](int x) { return static_cast<std::uint32_t>(x > 0 ? x : 0); };
  size = {nonnegative(w), nonnegative(h), nonnegative(pw), nonnegative(ph)};
  return PlatformError::none;
}

bool SdlPlatform::poll_event(Event& event) noexcept { return poll_event(event, nullptr, nullptr); }

bool SdlPlatform::poll_event(Event& event, EventObserver observer, void* user) noexcept {
  if (!initialized_) return false;
  // Retry a resize notification whose earlier size query failed.
  if (pending_resize_ && window_) {
    WindowSize size{};
    if (get_window_size(size) == PlatformError::none) {
      pending_resize_ = false;
      const bool same = has_last_resize_ && size.logical_width == last_resize_.logical_width &&
                        size.logical_height == last_resize_.logical_height &&
                        size.pixel_width == last_resize_.pixel_width &&
                        size.pixel_height == last_resize_.pixel_height;
      if (!same) {
        last_resize_ = size; has_last_resize_ = true;
        event = {EventType::window_resized, size};
        return true;
      }
    }
  }
  SDL_Event raw;
  while (SDL_PollEvent(&raw)) {
    if (observer) observer(raw, user);
    if (raw.type == SDL_EVENT_QUIT) {
      event = {EventType::quit_requested, {}};
      return true;
    }
    // Mouse events carry a windowID — drop events not addressed to our window
    // (and everything while no window exists).
    const bool mouse_event = raw.type == SDL_EVENT_MOUSE_MOTION ||
        raw.type == SDL_EVENT_MOUSE_BUTTON_DOWN || raw.type == SDL_EVENT_MOUSE_BUTTON_UP ||
        raw.type == SDL_EVENT_MOUSE_WHEEL;
    if (mouse_event) {
      if (!window_) continue;
      const auto owner = SDL_GetWindowID(window_);
      const auto ev_window = raw.type == SDL_EVENT_MOUSE_MOTION ? raw.motion.windowID
          : raw.type == SDL_EVENT_MOUSE_WHEEL ? raw.wheel.windowID : raw.button.windowID;
      if (ev_window != owner) continue;
    }
    if (raw.type == SDL_EVENT_MOUSE_MOTION &&
        (raw.motion.state & SDL_BUTTON_LMASK)) {
      event = {};
      event.type = EventType::mouse_motion;
      event.dx = static_cast<float>(raw.motion.xrel);
      event.dy = static_cast<float>(raw.motion.yrel);
      return true;
    }
    if (raw.type == SDL_EVENT_MOUSE_BUTTON_DOWN || raw.type == SDL_EVENT_MOUSE_BUTTON_UP) {
      event = {};
      event.type = EventType::mouse_button;
      event.button = static_cast<std::uint8_t>(raw.button.button);
      event.pressed = raw.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
      return true;
    }
    if (raw.type == SDL_EVENT_MOUSE_WHEEL) {
      event = {};
      event.type = EventType::mouse_wheel;
      event.wheel = static_cast<float>(raw.wheel.y);
      return true;
    }
    if (raw.type != SDL_EVENT_WINDOW_CLOSE_REQUESTED && raw.type != SDL_EVENT_WINDOW_RESIZED &&
        raw.type != SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) continue;
    if (!window_ || raw.window.windowID != SDL_GetWindowID(window_)) continue;
    if (raw.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
      event = {EventType::window_close_requested, {}};
      return true;
    }
    if (raw.type == SDL_EVENT_WINDOW_RESIZED || raw.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
      WindowSize size{};
      if (get_window_size(size) != PlatformError::none) { pending_resize_ = true; continue; }
      const bool same = has_last_resize_ && size.logical_width == last_resize_.logical_width &&
                        size.logical_height == last_resize_.logical_height &&
                        size.pixel_width == last_resize_.pixel_width &&
                        size.pixel_height == last_resize_.pixel_height;
      if (same) continue;
      last_resize_ = size;
      has_last_resize_ = true;
      event = {EventType::window_resized, size};
      return true;
    }
  }
  return false;
}

}  // namespace poko::platform
