#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-10: named design tokens shared by the UI maker and the runtime. A theme
// maps stable names to canonical text — `#RRGGBB`/`#RRGGBBAA` colors, `12dp`
// dimensions, `1.5` numbers, `"Segoe UI 9"` fonts — and a widget resolves its
// token through `{alias}` references to one literal. Switching skins changes
// values and never token names; the 2008 Classic set below is the reference
// skin and Flat ships the same names.
enum class TokenKind : std::uint8_t { Color, Dimension, Number, Font };

struct ThemeToken {
  std::string name;
  TokenKind kind = TokenKind::Color;
  std::string value;

  [[nodiscard]] bool operator==(const ThemeToken&) const = default;
};

struct Theme {
  std::string id;
  std::vector<ThemeToken> tokens;

  [[nodiscard]] const ThemeToken* find(std::string_view name) const;
  [[nodiscard]] bool operator==(const Theme&) const = default;
};

struct ResolveResult {
  std::optional<std::string> value;
  std::string code;
  std::string message;

  [[nodiscard]] bool ok() const { return value.has_value(); }
};

// Substitutes `{name}` references until the value is literal text. A failure
// carries one of "missing_token", "missing_reference", "reference_cycle",
// "depth_limit" or "malformed_reference", a message naming the chain, and no
// value.
[[nodiscard]] ResolveResult resolve_token(const Theme& theme, std::string_view name);

struct Rgba {
  std::uint8_t r = 0;
  std::uint8_t g = 0;
  std::uint8_t b = 0;
  std::uint8_t a = 255;

  [[nodiscard]] bool operator==(const Rgba&) const = default;
};

// Canonical color text only: `#RRGGBB` or `#RRGGBBAA` with case-insensitive
// digits; anything else is rejected.
[[nodiscard]] std::optional<Rgba> parse_hex_color(std::string_view text);

[[nodiscard]] const Theme& classic_theme();
[[nodiscard]] const Theme& flat_theme();

// Looks up a shipped skin by `Theme::id` ("classic", "flat"). Returns nullptr
// for an unknown id so a document naming a missing skin keeps the current one.
[[nodiscard]] const Theme* theme_by_id(std::string_view id);

}  // namespace poko::studio
