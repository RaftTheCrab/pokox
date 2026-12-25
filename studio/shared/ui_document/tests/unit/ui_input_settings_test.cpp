// LOC-08: remapping, reduced motion, color palette, font scale and persistence.
// Asserts the 256-action range, two compacted bindings per action, duplicate
// detection with distinct error codes, atomic rebinding, negative-duration
// clamping, WCAG contrast and distinct state colors for every palette, font
// clamping, and exact JSON round-trips where unknown keys are ignored and
// malformed documents are rejected without a settings value.
#include "poko/studio/ui_input_settings.hpp"

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <initializer_list>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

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

constexpr std::array<Palette, 5> kPalettes = {
    Palette::Default, Palette::Deuteranopia, Palette::Protanopia, Palette::Tritanopia,
    Palette::HighContrast};

Binding key(std::uint32_t code, std::uint8_t modifiers = 0) {
  return Binding{DeviceKind::Keyboard, code, modifiers};
}

Binding pad(std::uint32_t code, std::uint8_t modifiers = 0) {
  return Binding{DeviceKind::Gamepad, code, modifiers};
}

Binding touch(std::uint32_t code, std::uint8_t modifiers = 0) {
  return Binding{DeviceKind::Touch, code, modifiers};
}

bool bindings_are(const InputSettings& settings, std::uint32_t action,
                  std::initializer_list<Binding> expected) {
  return settings.bindings(action) == std::vector<Binding>(expected);
}

std::string binding_json(std::uint32_t action, const char* device, std::uint32_t code,
                         std::uint32_t modifiers) {
  return std::string("{\"action\":") + std::to_string(action) + ",\"device\":\"" + device +
         "\",\"code\":" + std::to_string(code) + ",\"modifiers\":" +
         std::to_string(modifiers) + "}";
}

std::string bindings_json(std::initializer_list<std::string> entries) {
  std::string result = "{\"bindings\":[";
  bool first = true;
  for (const std::string& entry : entries) {
    if (!first) result += ',';
    first = false;
    result += entry;
  }
  result += "]}";
  return result;
}

void check_parse_error(std::string_view text, InputSettingsError expected) {
  const InputSettingsParseResult result = InputSettings::from_json(text);
  CHECK(!result.ok());
  CHECK(!result.settings.has_value());
  CHECK(result.error == expected);
  CHECK(!result.message.empty());
}

void test_bindings() {
  InputSettings settings;
  CHECK(settings.bindings(0).empty());
  CHECK(!settings.action_for(key(65)).has_value());
  CHECK(!settings.binding(0, 0).has_value());
  CHECK(!settings.binding(0, 1).has_value());
  CHECK(!settings.binding(256, 0).has_value());
  CHECK(!settings.binding(0, 2).has_value());

  const InputSettingsResult bound = settings.rebind(0, {key(65)});
  CHECK(bound.ok());
  CHECK(bound.message.empty());
  CHECK(settings.binding(0, 0).has_value());
  CHECK(*settings.binding(0, 0) == key(65));
  CHECK(!settings.binding(0, 1).has_value());
  CHECK(bindings_are(settings, 0, {key(65)}));
  CHECK(settings.action_for(key(65)).has_value());
  CHECK(*settings.action_for(key(65)) == 0);

  const InputSettingsResult invalid = settings.rebind(256, {key(1)});
  CHECK(!invalid.ok());
  CHECK(invalid.error == InputSettingsError::invalid_action);
  CHECK(!invalid.message.empty());
  CHECK(bindings_are(settings, 0, {key(65)}));

  const InputSettingsResult too_many = settings.rebind(0, {key(70), key(71), key(72)});
  CHECK(too_many.error == InputSettingsError::invalid_value);
  CHECK(bindings_are(settings, 0, {key(65)}));

  CHECK(settings.rebind(1, {pad(1)}).ok());
  const InputSettingsResult duplicate = settings.rebind(2, {pad(1)});
  CHECK(duplicate.error == InputSettingsError::duplicate_binding);
  CHECK(duplicate.error != invalid.error);
  CHECK(settings.bindings(2).empty());

  CHECK(settings.rebind(3, {key(65, 1)}).ok());
  CHECK(*settings.binding(3, 0) == key(65, 1));
  const InputSettingsResult modifier_duplicate = settings.rebind(4, {key(65, 1)});
  CHECK(modifier_duplicate.error == InputSettingsError::duplicate_binding);
  CHECK(settings.bindings(4).empty());

  CHECK(settings.rebind(5, {key(80)}).ok());
  const InputSettingsResult atomic = settings.rebind(5, {key(81), pad(1)});
  CHECK(atomic.error == InputSettingsError::duplicate_binding);
  CHECK(bindings_are(settings, 5, {key(80)}));
  CHECK(!settings.action_for(key(81)).has_value());

  CHECK(settings.rebind(5, {key(81), touch(9, 4)}).ok());
  CHECK(bindings_are(settings, 5, {key(81), touch(9, 4)}));
  CHECK(settings.binding(5, 1).has_value());
  CHECK(*settings.binding(5, 1) == touch(9, 4));
  CHECK(*settings.action_for(touch(9, 4)) == 5);

  CHECK(settings.rebind(6, {key(90)}).ok());
  const InputSettingsResult repeated = settings.rebind(6, {key(91), key(91)});
  CHECK(repeated.error == InputSettingsError::duplicate_binding);
  CHECK(bindings_are(settings, 6, {key(90)}));

  const Binding unknown_device{static_cast<DeviceKind>(99), 5, 0};
  const InputSettingsResult bad_device = settings.rebind(8, {unknown_device});
  CHECK(bad_device.error == InputSettingsError::invalid_value);
  CHECK(settings.bindings(8).empty());

  CHECK(settings.rebind(0, {key(65)}).ok());

  CHECK(settings.rebind(7, {key(100), pad(2)}).ok());
  CHECK(bindings_are(settings, 7, {key(100), pad(2)}));
  CHECK(settings.clear_binding(7, 1).ok());
  CHECK(bindings_are(settings, 7, {key(100)}));
  CHECK(settings.clear_binding(7, 0).ok());
  CHECK(settings.bindings(7).empty());
  CHECK(settings.clear_binding(7, 0).ok());

  CHECK(settings.rebind(7, {key(100), pad(2)}).ok());
  CHECK(settings.clear_binding(7, 0).ok());
  CHECK(bindings_are(settings, 7, {pad(2)}));
  CHECK(*settings.binding(7, 0) == pad(2));
  CHECK(!settings.binding(7, 1).has_value());
  CHECK(settings.clear_binding(7, 0).ok());
  CHECK(settings.bindings(7).empty());

  const InputSettingsResult bad_slot = settings.clear_binding(7, 2);
  CHECK(bad_slot.error == InputSettingsError::invalid_slot);
  const InputSettingsResult bad_action = settings.clear_binding(256, 0);
  CHECK(bad_action.error == InputSettingsError::invalid_action);
  CHECK(settings.bindings(0).size() == 1);

  CHECK(settings.rebind(5, {}).ok());
  CHECK(settings.bindings(5).empty());
}

void test_motion() {
  CHECK(clamp_animation_ms(250, MotionPreference::Full) == 250);
  CHECK(clamp_animation_ms(1, MotionPreference::Full) == 1);
  CHECK(clamp_animation_ms(0, MotionPreference::Full) == 0);
  CHECK(clamp_animation_ms(-1, MotionPreference::Full) == 0);
  CHECK(clamp_animation_ms(-1000, MotionPreference::Full) == 0);
  CHECK(clamp_animation_ms(std::numeric_limits<std::int32_t>::min(),
                           MotionPreference::Full) == 0);
  CHECK(clamp_animation_ms(250, MotionPreference::Reduced) == 0);
  CHECK(clamp_animation_ms(-1, MotionPreference::Reduced) == 0);

  InputSettings settings;
  CHECK(settings.motion() == MotionPreference::Full);
  CHECK(settings.clamp_animation_ms(180) == 180);
  settings.set_motion(MotionPreference::Reduced);
  CHECK(settings.motion() == MotionPreference::Reduced);
  CHECK(settings.clamp_animation_ms(180) == 0);
  CHECK(settings.clamp_animation_ms(-5) == 0);
  settings.set_motion(MotionPreference::Full);
  CHECK(settings.clamp_animation_ms(-5) == 0);
}

void test_palettes() {
  for (const Palette palette : kPalettes) {
    const PaletteTokens tokens = palette_tokens(palette);
    CHECK(contrast_ratio(tokens.text, tokens.bg) >= 4.5);
    CHECK(contrast_ratio(tokens.state, tokens.bg) >= 4.5);
    CHECK(!(tokens.text == tokens.bg));
    CHECK(!(tokens.state == tokens.text));
    CHECK(!(tokens.state == tokens.bg));
  }

  for (std::size_t i = 0; i < kPalettes.size(); ++i) {
    const PaletteTokens current = palette_tokens(kPalettes[i]);
    const PaletteTokens next = palette_tokens(kPalettes[(i + 1) % kPalettes.size()]);
    CHECK(!(current.state == next.state));
    for (std::size_t j = i + 1; j < kPalettes.size(); ++j) {
      const PaletteTokens other = palette_tokens(kPalettes[j]);
      CHECK(!(current.state == other.state));
    }
  }

  const Rgba black{0, 0, 0, 255};
  const Rgba white{255, 255, 255, 255};
  const Rgba grey_777{119, 119, 119, 255};
  const Rgba grey_766{118, 118, 118, 255};
  CHECK(std::fabs(contrast_ratio(grey_777, white) - 4.476) < 0.01);
  CHECK(contrast_ratio(grey_777, white) < 4.5);
  CHECK(contrast_ratio(grey_766, white) >= 4.5);
  const Rgba translucent_white{255, 255, 255, 0};
  CHECK(std::fabs(relative_luminance(black)) < 1e-12);
  CHECK(std::fabs(relative_luminance(white) - 1.0) < 1e-12);
  CHECK(std::fabs(relative_luminance(translucent_white) - 1.0) < 1e-12);
  CHECK(std::fabs(contrast_ratio(black, white) - 21.0) < 1e-9);
  const Rgba mid_grey{128, 128, 128, 255};
  CHECK(std::fabs(contrast_ratio(mid_grey, white) - 3.948) < 0.01);
  CHECK(std::fabs(contrast_ratio(white, black) - 21.0) < 1e-9);
}

void test_font_scale() {
  InputSettings settings;
  CHECK(settings.font_scale_percent() == 100);

  settings.set_font_scale(150);
  CHECK(settings.font_scale_percent() == 150);
  settings.set_font_scale(99);
  CHECK(settings.font_scale_percent() == 100);
  settings.set_font_scale(201);
  CHECK(settings.font_scale_percent() == 200);
  settings.set_font_scale(0);
  CHECK(settings.font_scale_percent() == 100);
  settings.set_font_scale(-40);
  CHECK(settings.font_scale_percent() == 100);
  settings.set_font_scale(1000);
  CHECK(settings.font_scale_percent() == 200);
  settings.set_font_scale(175);
  CHECK(settings.font_scale_percent() == 175);
}

void test_json_round_trip() {
  InputSettings settings;
  settings.set_motion(MotionPreference::Reduced);
  settings.set_palette(Palette::Tritanopia);
  settings.set_font_scale(175);
  CHECK(settings.rebind(0, {key(32, 1), pad(1, 0)}).ok());
  CHECK(settings.rebind(7, {touch(3, 2)}).ok());
  CHECK(settings.rebind(255, {key(4294967295u, 255), touch(0, 128)}).ok());

  const std::string json = settings.to_json();
  CHECK(json ==
        "{\"version\":1,\"motion\":\"reduced\",\"palette\":\"tritanopia\","
        "\"font_scale\":175,\"bindings\":["
        "{\"action\":0,\"device\":\"keyboard\",\"code\":32,\"modifiers\":1},"
        "{\"action\":0,\"device\":\"gamepad\",\"code\":1,\"modifiers\":0},"
        "{\"action\":7,\"device\":\"touch\",\"code\":3,\"modifiers\":2},"
        "{\"action\":255,\"device\":\"keyboard\",\"code\":4294967295,\"modifiers\":255},"
        "{\"action\":255,\"device\":\"touch\",\"code\":0,\"modifiers\":128}]}");
  const InputSettingsParseResult parsed = InputSettings::from_json(json);
  CHECK(parsed.ok());
  CHECK(parsed.settings.has_value());
  if (parsed.settings.has_value()) {
    CHECK(*parsed.settings == settings);
    CHECK(parsed.settings->to_json() == json);
    CHECK(parsed.settings->bindings(255).size() == 2);
    CHECK(parsed.settings->font_scale_percent() == 175);
  }

  const InputSettings empty_settings;
  CHECK(empty_settings.to_json() ==
        "{\"version\":1,\"motion\":\"full\",\"palette\":\"default\","
        "\"font_scale\":100,\"bindings\":[]}");
  const InputSettingsParseResult empty_parsed =
      InputSettings::from_json(empty_settings.to_json());
  CHECK(empty_parsed.ok());
  if (empty_parsed.settings.has_value()) {
    CHECK(*empty_parsed.settings == empty_settings);
    CHECK(empty_parsed.settings->to_json() == empty_settings.to_json());
  }

  for (const Palette palette : kPalettes) {
    InputSettings each;
    each.set_motion(MotionPreference::Reduced);
    each.set_palette(palette);
    each.set_font_scale(InputSettings::kMaxFontScalePercent);
    const InputSettingsParseResult round = InputSettings::from_json(each.to_json());
    CHECK(round.ok());
    if (round.settings.has_value()) {
      CHECK(*round.settings == each);
      CHECK(round.settings->motion() == MotionPreference::Reduced);
      CHECK(round.settings->palette() == palette);
      CHECK(round.settings->font_scale_percent() == 200);
    }
  }
}

void test_json_forward_compatibility() {
  const std::string json =
      "{\"version\":1,\"future\":{\"nested\":[true,null,3]},"
      "\"motion\":\"reduced\",\"palette\":\"protanopia\",\"font_scale\":125,"
      "\"bindings\":[{\"action\":9,\"device\":\"gamepad\",\"code\":2,"
      "\"modifiers\":0,\"label\":\"jump\"}],\"another\":\"ignored\"}";
  const InputSettingsParseResult parsed = InputSettings::from_json(json);
  CHECK(parsed.ok());
  if (parsed.settings.has_value()) {
    CHECK(parsed.settings->motion() == MotionPreference::Reduced);
    CHECK(parsed.settings->palette() == Palette::Protanopia);
    CHECK(parsed.settings->font_scale_percent() == 125);
    CHECK(bindings_are(*parsed.settings, 9, {pad(2)}));
  }

  const InputSettingsParseResult missing = InputSettings::from_json("{}");
  CHECK(missing.ok());
  if (missing.settings.has_value()) {
    CHECK(*missing.settings == InputSettings{});
  }

  const InputSettingsParseResult distinguished = InputSettings::from_json(bindings_json(
      {binding_json(0, "keyboard", 65, 0), binding_json(1, "keyboard", 65, 1)}));
  CHECK(distinguished.ok());
  if (distinguished.settings.has_value()) {
    CHECK(bindings_are(*distinguished.settings, 0, {key(65, 0)}));
    CHECK(bindings_are(*distinguished.settings, 1, {key(65, 1)}));
  }
}

void test_json_rejections() {
  check_parse_error("", InputSettingsError::malformed_json);
  check_parse_error("{", InputSettingsError::malformed_json);
  check_parse_error("{\"version\":1} trailing", InputSettingsError::malformed_json);
  check_parse_error("[]", InputSettingsError::invalid_value);
  check_parse_error("{\"version\":2}", InputSettingsError::invalid_value);
  check_parse_error("{\"version\":\"1\"}", InputSettingsError::invalid_value);
  check_parse_error("{\"motion\":\"fast\"}", InputSettingsError::invalid_value);
  check_parse_error("{\"motion\":1}", InputSettingsError::invalid_value);
  check_parse_error("{\"palette\":\"neon\"}", InputSettingsError::invalid_value);
  check_parse_error("{\"font_scale\":99}", InputSettingsError::invalid_value);
  check_parse_error("{\"font_scale\":201}", InputSettingsError::invalid_value);
  check_parse_error("{\"font_scale\":150.5}", InputSettingsError::invalid_value);
  check_parse_error("{\"font_scale\":\"150\"}", InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":{}}", InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[{\"action\":0,\"device\":\"keyboard\",\"code\":1}]}",
                    InputSettingsError::invalid_value);
  check_parse_error(
      "{\"bindings\":[{\"action\":0,\"device\":\"keyboard\",\"modifiers\":0}]}",
      InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[{\"action\":0,\"device\":\"mouse\",\"code\":1,"
                    "\"modifiers\":0}]}",
                    InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[{\"action\":\"0\",\"device\":\"keyboard\",\"code\":1,"
                    "\"modifiers\":0}]}",
                    InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[" + binding_json(256, "keyboard", 1, 0) + "]}",
                    InputSettingsError::invalid_action);
  check_parse_error("{\"bindings\":[{\"action\":-1,\"device\":\"keyboard\",\"code\":1,"
                    "\"modifiers\":0}]}",
                    InputSettingsError::invalid_action);
  check_parse_error("{\"bindings\":[{\"action\":1.5,\"device\":\"keyboard\",\"code\":1,"
                    "\"modifiers\":0}]}",
                    InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[{\"action\":0,\"device\":\"keyboard\",\"code\":-1,"
                    "\"modifiers\":0}]}",
                    InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[{\"action\":0,\"device\":\"keyboard\","
                    "\"code\":4294967296,\"modifiers\":0}]}",
                    InputSettingsError::invalid_value);
  check_parse_error("{\"bindings\":[" + binding_json(0, "keyboard", 1, 256) + "]}",
                    InputSettingsError::invalid_value);
  check_parse_error(bindings_json({binding_json(0, "keyboard", 65, 0),
                                   binding_json(1, "keyboard", 65, 0)}),
                    InputSettingsError::duplicate_binding);
  check_parse_error(bindings_json({binding_json(0, "keyboard", 65, 0),
                                   binding_json(0, "keyboard", 65, 0)}),
                    InputSettingsError::duplicate_binding);
  check_parse_error(bindings_json({binding_json(0, "keyboard", 1, 0),
                                   binding_json(0, "keyboard", 2, 0),
                                   binding_json(0, "keyboard", 3, 0)}),
                    InputSettingsError::invalid_value);

  check_parse_error(
      "{\"version\":1,\"motion\":\"reduced\",\"palette\":\"default\","
      "\"font_scale\":150,\"bindings\":[{\"action\":0,\"device\":\"keyboard\","
      "\"code\":1,\"modifiers\":0}],\"font_scale\":99}",
      InputSettingsError::invalid_value);
}

}  // namespace

int main() {
  test_bindings();
  test_motion();
  test_palettes();
  test_font_scale();
  test_json_round_trip();
  test_json_forward_compatibility();
  test_json_rejections();
  if (failures != 0) {
    std::fprintf(stderr, "ui_input_settings_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_input_settings_test: all checks passed\n");
  return 0;
}
