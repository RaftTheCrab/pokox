// STU-10: theme tokens and the two shipped skins. Asserts that Classic and Flat
// expose the same token-name set, that every token resolves to literal text
// (colors also parse), alias chains, the missing/cycle/depth error codes,
// legible accent pairs, and the canonical hex parser.
#include "poko/studio/ui_theme.hpp"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <optional>
#include <set>
#include <string>
#include <string_view>

namespace {

int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                  \
    }                                                              \
  } while (0)

using namespace poko::studio;

constexpr std::string_view kRequiredTokens[] = {
    "color.window",      "color.panel",       "color.text",   "color.text.disabled",
    "color.bevel.light", "color.bevel.dark",  "color.accent", "color.accent.text",
    "space.s",           "space.m",           "space.l",      "radius.panel",
    "font.ui",           "font.ui.small",
};

std::set<std::string> token_names(const Theme& theme) {
  std::set<std::string> names;
  for (const ThemeToken& token : theme.tokens) names.insert(token.name);
  return names;
}

std::optional<Rgba> resolved_color(const Theme& theme, std::string_view name) {
  const ResolveResult result = resolve_token(theme, name);
  if (!result.ok()) return std::nullopt;
  return parse_hex_color(*result.value);
}

double linear_channel(std::uint8_t channel) {
  const double value = static_cast<double>(channel) / 255.0;
  return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

double relative_luminance(const Rgba& color) {
  return 0.2126 * linear_channel(color.r) + 0.7152 * linear_channel(color.g) +
         0.0722 * linear_channel(color.b);
}

double contrast_ratio(const Rgba& a, const Rgba& b) {
  const double lighter = std::max(relative_luminance(a), relative_luminance(b));
  const double darker = std::min(relative_luminance(a), relative_luminance(b));
  return (lighter + 0.05) / (darker + 0.05);
}

Rgba rgba(std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
  return Rgba{r, g, b, a};
}

void test_token_names() {
  const std::set<std::string> classic = token_names(classic_theme());
  const std::set<std::string> flat = token_names(flat_theme());
  CHECK(classic == flat);
  CHECK(classic.size() >= std::size(kRequiredTokens));

  for (const std::string_view name : kRequiredTokens) {
    CHECK(classic_theme().find(name) != nullptr);
    CHECK(flat_theme().find(name) != nullptr);
  }

  CHECK(classic_theme().id == "classic");
  CHECK(flat_theme().id == "flat");
  CHECK(classic_theme().find("color.window") != nullptr);
  CHECK(classic_theme().find("color.nope") == nullptr);

  const ThemeToken* window = classic_theme().find("color.window");
  CHECK(window != nullptr && window->kind == TokenKind::Color);
  const ThemeToken* space = classic_theme().find("space.m");
  CHECK(space != nullptr && space->kind == TokenKind::Dimension);
  const ThemeToken* stroke = classic_theme().find("stroke.bevel");
  CHECK(stroke != nullptr && stroke->kind == TokenKind::Number);
  const ThemeToken* font = classic_theme().find("font.ui");
  CHECK(font != nullptr && font->kind == TokenKind::Font);
}

void test_skin_literals(const Theme& theme) {
  for (const ThemeToken& token : theme.tokens) {
    const ResolveResult result = resolve_token(theme, token.name);
    CHECK(result.ok());
    if (!result.ok()) {
      std::fprintf(stderr, "  %s/%s: %s\n", theme.id.c_str(), token.name.c_str(),
                   result.message.c_str());
      continue;
    }
    CHECK(!result.value->empty());
    CHECK(result.value->find('{') == std::string::npos);
    CHECK(result.value->find('}') == std::string::npos);
    if (token.kind == TokenKind::Color) {
      CHECK(parse_hex_color(*result.value).has_value());
    }
  }

  const ResolveResult light = resolve_token(theme, "color.bevel.light");
  const ResolveResult dark = resolve_token(theme, "color.bevel.dark");
  CHECK(light.ok() && dark.ok());
  CHECK(light.value != dark.value);

  const ResolveResult accent = resolve_token(theme, "color.accent");
  const ResolveResult accent_text = resolve_token(theme, "color.accent.text");
  const ResolveResult text = resolve_token(theme, "color.text");
  CHECK(accent.ok() && accent_text.ok() && text.ok());
  CHECK(accent.value != text.value);
  CHECK(accent.value != accent_text.value);

  const std::optional<Rgba> window_color = resolved_color(theme, "color.window");
  const std::optional<Rgba> accent_color = resolved_color(theme, "color.accent");
  const std::optional<Rgba> accent_text_color =
      resolved_color(theme, "color.accent.text");
  CHECK(window_color.has_value());
  CHECK(accent_color.has_value());
  CHECK(accent_text_color.has_value());
  if (window_color && accent_color && accent_text_color) {
    CHECK(contrast_ratio(*accent_color, *window_color) >= 3.0);
    CHECK(contrast_ratio(*accent_text_color, *accent_color) >= 4.5);
  }
}

void test_classic_example() {
  const Theme& classic = classic_theme();
  const ResolveResult radius = resolve_token(classic, "radius.panel");
  CHECK(radius.ok() && *radius.value == "0dp");

  const ResolveResult font = resolve_token(classic, "font.ui");
  CHECK(font.ok() && *font.value == "\"Segoe UI 9\"");
  const ResolveResult small_font = resolve_token(classic, "font.ui.small");
  CHECK(small_font.ok() && *small_font.value == "\"Segoe UI 8\"");

  const ResolveResult stroke = resolve_token(classic, "stroke.bevel");
  CHECK(stroke.ok() && *stroke.value == "1");

  const ResolveResult focus = resolve_token(classic, "color.focus");
  const ResolveResult accent = resolve_token(classic, "color.accent");
  CHECK(focus.ok() && accent.ok());
  CHECK(focus.value == accent.value);

  const ResolveResult flat_radius = resolve_token(flat_theme(), "radius.panel");
  CHECK(flat_radius.ok() && *flat_radius.value == "6dp");
}

void test_alias_chain() {
  const Theme theme{
      "test_aliases",
      {
          {"color.base", TokenKind::Color, "#112233"},
          {"color.mid", TokenKind::Color, "{color.base}"},
          {"color.top", TokenKind::Color, "{color.mid}"},
          {"font.composed", TokenKind::Font, "{color.mid} frame"},
      },
  };

  const ResolveResult base = resolve_token(theme, "color.base");
  CHECK(base.ok() && *base.value == "#112233");

  const ResolveResult mid = resolve_token(theme, "color.mid");
  CHECK(mid.ok() && *mid.value == "#112233");

  const ResolveResult top = resolve_token(theme, "color.top");
  CHECK(top.ok() && *top.value == "#112233");

  const ResolveResult composed = resolve_token(theme, "font.composed");
  CHECK(composed.ok() && *composed.value == "#112233 frame");
}

void test_missing_reference() {
  const Theme theme{
      "test_missing",
      {
          {"color.panel", TokenKind::Color, "{color.absent}"},
          {"color.unclosed", TokenKind::Color, "{color.panel"},
          {"color.empty", TokenKind::Color, "{}"},
          {"color.stray", TokenKind::Color, "color.panel}"},
      },
  };

  const ResolveResult dangling = resolve_token(theme, "color.panel");
  CHECK(!dangling.ok());
  CHECK(!dangling.value.has_value());
  CHECK(dangling.code == "missing_reference");
  CHECK(!dangling.message.empty());

  const ResolveResult unknown = resolve_token(theme, "color.nope");
  CHECK(!unknown.ok());
  CHECK(!unknown.value.has_value());
  CHECK(unknown.code == "missing_token");
  CHECK(unknown.code != dangling.code);

  CHECK(resolve_token(theme, "color.unclosed").code == "malformed_reference");
  CHECK(resolve_token(theme, "color.empty").code == "malformed_reference");
  CHECK(resolve_token(theme, "color.stray").code == "malformed_reference");
}

void test_cycle() {
  const Theme theme{
      "test_cycle",
      {
          {"color.a", TokenKind::Color, "{color.b}"},
          {"color.b", TokenKind::Color, "{color.a}"},
          {"color.self", TokenKind::Color, "{color.self}"},
      },
  };

  const ResolveResult cycle = resolve_token(theme, "color.a");
  CHECK(!cycle.ok());
  CHECK(!cycle.value.has_value());
  CHECK(cycle.code == "reference_cycle");
  CHECK(cycle.code != "missing_reference");
  CHECK(cycle.message.find("color.a") != std::string::npos);
  CHECK(cycle.message.find("color.b") != std::string::npos);

  const ResolveResult self = resolve_token(theme, "color.self");
  CHECK(!self.ok());
  CHECK(!self.value.has_value());
  CHECK(self.code == "reference_cycle");

  const Theme three{ "test_cycle3",
                     {
                         {"color.x", TokenKind::Color, "{color.y}"},
                         {"color.y", TokenKind::Color, "{color.z}"},
                         {"color.z", TokenKind::Color, "{color.x}"},
                     } };
  const ResolveResult deep_cycle = resolve_token(three, "color.x");
  CHECK(!deep_cycle.ok());
  CHECK(deep_cycle.code == "reference_cycle");
  CHECK(deep_cycle.message.find("color.z") != std::string::npos);
}

void test_depth_cap() {
  Theme at_limit;
  at_limit.id = "test_deep_32";
  for (int i = 0; i <= 32; ++i) {
    const std::string name = "color.t" + std::to_string(i);
    const std::string value =
        i == 32 ? "#000000" : "{color.t" + std::to_string(i + 1) + "}";
    at_limit.tokens.push_back({name, TokenKind::Color, value});
  }

  const ResolveResult allowed = resolve_token(at_limit, "color.t0");
  CHECK(allowed.ok() && *allowed.value == "#000000");

  Theme over_limit = at_limit;
  over_limit.id = "test_deep_33";
  over_limit.tokens.insert(over_limit.tokens.begin(),
                           {"color.t-1", TokenKind::Color, "{color.t0}"});

  const ResolveResult deep = resolve_token(over_limit, "color.t-1");
  CHECK(!deep.ok());
  CHECK(!deep.value.has_value());
  CHECK(deep.code == "depth_limit");
  CHECK(deep.message.find("limit of 32 hops") != std::string::npos);
}

void test_expansion_budget() {
  Theme theme;
  theme.id = "test_wide";
  for (int i = 0; i < 21; ++i) {
    const std::string name = "color.w" + std::to_string(i);
    std::string value = "#000000";
    if (i != 20) {
      const std::string ref = "{color.w" + std::to_string(i + 1) + "}";
      value = ref + ref;
    }
    theme.tokens.push_back({name, TokenKind::Color, value});
  }

  const ResolveResult wide = resolve_token(theme, "color.w0");
  CHECK(!wide.ok());
  CHECK(!wide.value.has_value());
  CHECK(wide.code == "expansion_limit");

  Theme large_alias;
  large_alias.id = "test_large_alias";
  large_alias.tokens.push_back(
      {"size.blob", TokenKind::Dimension, std::string(600 * 1024, 'x')});
  large_alias.tokens.push_back({"size.alias", TokenKind::Dimension, "{size.blob}"});
  large_alias.tokens.push_back(
      {"size.huge", TokenKind::Dimension, std::string((1u << 20) + 1, 'y')});

  const ResolveResult alias = resolve_token(large_alias, "size.alias");
  CHECK(alias.ok() && alias.value->size() == 600 * 1024);

  const ResolveResult huge = resolve_token(large_alias, "size.huge");
  CHECK(!huge.ok());
  CHECK(huge.code == "expansion_limit");
}

void test_parse_hex_color() {
  CHECK(parse_hex_color("#ECE9D8") == std::optional<Rgba>{rgba(236, 233, 216, 255)});
  CHECK(parse_hex_color("#316ac5") == std::optional<Rgba>{rgba(49, 106, 197, 255)});
  CHECK(parse_hex_color("#316AC580") == std::optional<Rgba>{rgba(49, 106, 197, 128)});

  CHECK(!parse_hex_color("#ECE9D").has_value());
  CHECK(!parse_hex_color("#ECE9D8F").has_value());
  CHECK(!parse_hex_color("#GGGGGG").has_value());
  CHECK(!parse_hex_color("ECE9D8").has_value());
  CHECK(!parse_hex_color("").has_value());
  CHECK(!parse_hex_color("#ECE9D8 ").has_value());
  CHECK(!parse_hex_color("#-12345").has_value());
  CHECK(!parse_hex_color("#1234567").has_value());
}

}  // namespace

int main() {
  test_token_names();
  test_skin_literals(classic_theme());
  test_skin_literals(flat_theme());
  test_classic_example();
  test_alias_chain();
  test_missing_reference();
  test_cycle();
  test_depth_cap();
  test_expansion_budget();
  test_parse_hex_color();
  if (failures != 0) {
    std::fprintf(stderr, "ui_theme_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_theme_test: all checks passed\n");
  return 0;
}
