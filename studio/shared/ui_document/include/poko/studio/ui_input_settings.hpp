#pragma once

#include "poko/studio/ui_theme.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// LOC-08: input accessibility settings shared by the options screen and the
// runtime. There are 256 actions with ids 0..255; each holds zero, one or two
// bindings compacted towards slot 0. A binding is the exact triple of device,
// code and modifier bits, and that triple may appear only once across all
// actions and both slots — the same code with different modifiers is a
// different binding. `rebind` validates the action range, every device and the
// whole replacement before writing, so a rejected rebind leaves every action
// untouched and reports `invalid_action`, `invalid_value` or
// `duplicate_binding` with a message. `clear_binding` likewise reports
// `invalid_action` or `invalid_slot`, treats an already-empty slot as success,
// and compacts a remaining second binding into slot 0.
//
// `MotionPreference::Full` keeps a non-negative animation duration and
// `Reduced` maps every duration to 0; a negative base duration is clamped to 0
// in both modes instead of being rejected. Font scale is an integer percentage
// clamped to 100..200 on set, so every stored value round-trips unchanged.
//
// Each palette publishes background, text and critical-state colors. Every
// palette's text/background pair meets WCAG AA 4.5:1, and the state color
// meets 4.5:1 against the background and differs from the background, text and
// the state color of the adjacent palettes, so the shell can pair state color
// with an icon or label instead of carrying critical state by hue alone.
// `relative_luminance` and `contrast_ratio` implement WCAG 2.x over the RGB
// channels and ignore alpha.
//
// `to_json` emits one version 1 object with the keys `version`, `motion`,
// `palette`, `font_scale` and `bindings`; each binding object has `action`,
// `device`, `code` and `modifiers`. `from_json` ignores unknown keys at every
// level, uses defaults for absent top-level keys, and rejects malformed
// syntax, non-object roots, wrong types, unknown enum names, incomplete or
// out-of-range binding fields, unsupported versions and duplicate bindings.
// A failure carries `malformed_json`, `invalid_value`, `invalid_action` or
// `duplicate_binding`, a message, and no settings value, so nothing is
// partially applied. On success `from_json(to_json(settings)) == settings` and
// serializing the parsed value reproduces the same text.
enum class DeviceKind : std::uint8_t { Keyboard, Gamepad, Touch };

struct Binding {
  DeviceKind device = DeviceKind::Keyboard;
  std::uint32_t code = 0;
  std::uint8_t modifiers = 0;

  [[nodiscard]] bool operator==(const Binding&) const = default;
};

enum class MotionPreference : std::uint8_t { Full, Reduced };

enum class Palette : std::uint8_t { Default, Deuteranopia, Protanopia, Tritanopia, HighContrast };

struct PaletteTokens {
  Rgba bg;
  Rgba text;
  Rgba state;

  [[nodiscard]] bool operator==(const PaletteTokens&) const = default;
};

enum class InputSettingsError : std::uint8_t {
  none = 0,
  invalid_action,
  invalid_slot,
  duplicate_binding,
  invalid_value,
  malformed_json,
};

struct InputSettingsResult {
  InputSettingsError error = InputSettingsError::none;
  std::string message;

  [[nodiscard]] bool ok() const { return error == InputSettingsError::none; }
};

struct InputSettingsParseResult;

class InputSettings {
 public:
  static constexpr std::size_t kActionCount = 256;
  static constexpr std::size_t kMaxBindingsPerAction = 2;
  static constexpr std::int32_t kMinFontScalePercent = 100;
  static constexpr std::int32_t kMaxFontScalePercent = 200;

  InputSettings() = default;

  [[nodiscard]] std::optional<Binding> binding(std::uint32_t action, std::size_t slot) const;
  [[nodiscard]] std::vector<Binding> bindings(std::uint32_t action) const;
  [[nodiscard]] std::optional<std::uint32_t> action_for(const Binding& binding) const;

  [[nodiscard]] InputSettingsResult rebind(std::uint32_t action,
                                           const std::vector<Binding>& bindings);
  [[nodiscard]] InputSettingsResult clear_binding(std::uint32_t action, std::size_t slot);

  [[nodiscard]] MotionPreference motion() const { return motion_; }
  void set_motion(MotionPreference motion) { motion_ = motion; }
  [[nodiscard]] std::int32_t clamp_animation_ms(std::int32_t base_ms) const;

  [[nodiscard]] Palette palette() const { return palette_; }
  void set_palette(Palette palette) { palette_ = palette; }

  [[nodiscard]] std::int32_t font_scale_percent() const { return font_scale_percent_; }
  void set_font_scale(std::int32_t percent);

  [[nodiscard]] std::string to_json() const;
  [[nodiscard]] static InputSettingsParseResult from_json(std::string_view text);

  [[nodiscard]] bool operator==(const InputSettings&) const = default;

 private:
  using SlotArray = std::array<std::optional<Binding>, kMaxBindingsPerAction>;

  [[nodiscard]] static bool valid_device(DeviceKind device);

  std::array<SlotArray, kActionCount> slots_{};
  MotionPreference motion_ = MotionPreference::Full;
  Palette palette_ = Palette::Default;
  std::int32_t font_scale_percent_ = kMinFontScalePercent;
};

struct InputSettingsParseResult {
  std::optional<InputSettings> settings;
  InputSettingsError error = InputSettingsError::none;
  std::string message;

  [[nodiscard]] bool ok() const { return settings.has_value(); }
};

[[nodiscard]] std::int32_t clamp_animation_ms(std::int32_t base_ms,
                                              MotionPreference preference);
[[nodiscard]] PaletteTokens palette_tokens(Palette palette);
[[nodiscard]] double relative_luminance(const Rgba& color);
[[nodiscard]] double contrast_ratio(const Rgba& a, const Rgba& b);

}  // namespace poko::studio
