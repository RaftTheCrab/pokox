#pragma once

#include "poko/studio/ui_theme.hpp"

#include <string>
#include <utility>

namespace poko::render {

// RC-1 arena skin: charcoal surfaces, one hot accent, gold for progress. The
// token names are the ones sdl_ui_renderer.hpp and PkuiPass resolve, so the
// window, the tests and the compositor draw the same palette.
inline studio::Theme arena_theme() {
  using studio::Theme;
  using studio::ThemeToken;
  using studio::TokenKind;
  Theme theme;
  theme.id = "arena-neon";
  const auto add = [&theme](std::string name, std::string value) {
    theme.tokens.push_back(ThemeToken{std::move(name), TokenKind::Color, std::move(value)});
  };
  add("color.window", "#0E1016FF");
  add("color.panel", "#171A23FF");
  add("color.panel.edge", "#2A2F3DFF");
  add("color.text", "#E6E8EEFF");
  add("color.text.disabled", "#9AA0B4FF");
  add("color.accent", "#E04A70FF");
  add("color.accent.text", "#FFFFFFFF");
  add("color.button.hover", "#232838FF");
  add("color.bevel.light", "#3A4054FF");
  add("color.bevel.dark", "#2A2F3DFF");
  add("color.track", "#262B38FF");
  add("color.ok", "#4ECB8DFF");
  add("color.danger", "#E05252FF");
  add("color.gold", "#F0CE5CFF");
  add("color.scrim", "#07090FD9");
  add("color.transparent", "#00000000");
  return theme;
}

}  // namespace poko::render
