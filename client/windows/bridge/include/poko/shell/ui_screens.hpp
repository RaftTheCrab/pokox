#pragma once

#include "poko/render/arena_theme.hpp"
#include "poko/render/pkui_pass.hpp"
#include "poko/render/sdl_ui_renderer.hpp"
#include "poko/studio/ui_theme.hpp"

#include <array>
#include <cstddef>
#include <map>
#include <string>
#include <string_view>

namespace poko::shell {

// RC-1 Phase 2: every screen is data. The manager owns one retained PkuiPass
// per screen (layout, focus ring and pointer state survive frames) and hands
// the window a tessellation input for whichever screen is showing.
enum class ScreenId : std::size_t {
  Title = 0,
  Library,
  PlayHud,
  Pause,
  Results,
  Settings,
  Count,
};

inline constexpr std::size_t kScreenCount = static_cast<std::size_t>(ScreenId::Count);

class UiScreens {
 public:
  UiScreens();

  // Loads <ui_dir>/{title,library,play_hud,pause,results,settings}.ui.json,
  // compiles each through the STU-09 blob and applies the arena theme.
  [[nodiscard]] bool load(std::string_view ui_dir, std::string* out_error);
  void resize(int width, int height);

  [[nodiscard]] render::PkuiPass& pass(ScreenId id);
  [[nodiscard]] const render::PkuiPass& pass(ScreenId id) const;

  [[nodiscard]] render::UiRenderInputs inputs(ScreenId id, const render::FontAtlas& regular,
                                              const render::FontAtlas& strong) const;

  // Per-frame overrides keyed by node id, shared by every screen.
  std::map<std::string, std::string> text;
  std::map<std::string, float> ratio;

  [[nodiscard]] static const char* screen_name(ScreenId id);
  [[nodiscard]] bool loaded() const { return loaded_; }

 private:
  std::array<render::PkuiPass, kScreenCount> passes_;
  std::array<std::string, kScreenCount> files_;
  studio::Theme theme_;
  bool loaded_ = false;
};

}  // namespace poko::shell
