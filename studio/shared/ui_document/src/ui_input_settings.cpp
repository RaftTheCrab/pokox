#include "poko/studio/ui_input_settings.hpp"

#include "poko/foundation/json.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::studio {
namespace {

constexpr PaletteTokens kPalettes[] = {
    {Rgba{0x1E, 0x1F, 0x22, 0xFF}, Rgba{0xF2, 0xF3, 0xF5, 0xFF},
     Rgba{0xFF, 0xB0, 0x00, 0xFF}},
    {Rgba{0x10, 0x14, 0x18, 0xFF}, Rgba{0xF5, 0xF7, 0xFA, 0xFF},
     Rgba{0x4D, 0xA3, 0xFF, 0xFF}},
    {Rgba{0x14, 0x12, 0x10, 0xFF}, Rgba{0xFF, 0xF8, 0xF0, 0xFF},
     Rgba{0x3F, 0xA9, 0xF5, 0xFF}},
    {Rgba{0x12, 0x12, 0x16, 0xFF}, Rgba{0xF8, 0xF8, 0xFC, 0xFF},
     Rgba{0xFF, 0x7A, 0x45, 0xFF}},
    {Rgba{0x00, 0x00, 0x00, 0xFF}, Rgba{0xFF, 0xFF, 0xFF, 0xFF},
     Rgba{0xFF, 0xFF, 0x00, 0xFF}},
};

constexpr std::size_t kPaletteCount = sizeof(kPalettes) / sizeof(kPalettes[0]);

const char* device_name(DeviceKind device) {
  switch (device) {
    case DeviceKind::Keyboard: return "keyboard";
    case DeviceKind::Gamepad: return "gamepad";
    case DeviceKind::Touch: return "touch";
  }
  return "keyboard";
}

std::optional<DeviceKind> device_from_name(std::string_view name) {
  if (name == "keyboard") return DeviceKind::Keyboard;
  if (name == "gamepad") return DeviceKind::Gamepad;
  if (name == "touch") return DeviceKind::Touch;
  return std::nullopt;
}

const char* motion_name(MotionPreference motion) {
  switch (motion) {
    case MotionPreference::Full: return "full";
    case MotionPreference::Reduced: return "reduced";
  }
  return "full";
}

std::optional<MotionPreference> motion_from_name(std::string_view name) {
  if (name == "full") return MotionPreference::Full;
  if (name == "reduced") return MotionPreference::Reduced;
  return std::nullopt;
}

const char* palette_name(Palette palette) {
  switch (palette) {
    case Palette::Default: return "default";
    case Palette::Deuteranopia: return "deuteranopia";
    case Palette::Protanopia: return "protanopia";
    case Palette::Tritanopia: return "tritanopia";
    case Palette::HighContrast: return "high_contrast";
  }
  return "default";
}

std::optional<Palette> palette_from_name(std::string_view name) {
  if (name == "default") return Palette::Default;
  if (name == "deuteranopia") return Palette::Deuteranopia;
  if (name == "protanopia") return Palette::Protanopia;
  if (name == "tritanopia") return Palette::Tritanopia;
  if (name == "high_contrast") return Palette::HighContrast;
  return std::nullopt;
}

bool is_integer(double value) {
  return std::isfinite(value) && std::floor(value) == value;
}

bool read_integer(const json::Value& value, std::int64_t minimum, std::int64_t maximum,
                  const std::string& path, std::int64_t* out, std::string* message) {
  if (!value.is(json::Value::Type::Number) || !is_integer(value.number)) {
    *message = path + ": expected a whole number";
    return false;
  }
  if (value.number < static_cast<double>(minimum) ||
      value.number > static_cast<double>(maximum)) {
    *message = path + ": number is out of range";
    return false;
  }
  *out = static_cast<std::int64_t>(value.number);
  return true;
}

struct ParsedBinding {
  std::uint32_t action = 0;
  Binding binding;
};

bool parse_binding(const json::Value& value, const std::string& path, ParsedBinding* out,
                   InputSettingsError* error_code, std::string* message) {
  *error_code = InputSettingsError::invalid_value;
  if (!value.is(json::Value::Type::Object)) {
    *message = path + ": expected an object";
    return false;
  }

  const json::Value* action = value.get("action");
  if (action == nullptr) {
    *message = path + ": missing 'action'";
    return false;
  }
  if (!action->is(json::Value::Type::Number) || !is_integer(action->number)) {
    *message = path + ".action: expected a whole number";
    return false;
  }
  if (action->number < 0.0 || action->number > 255.0) {
    *error_code = InputSettingsError::invalid_action;
    *message = path + ".action: expected an action id in 0..255";
    return false;
  }
  out->action = static_cast<std::uint32_t>(action->number);

  const json::Value* device = value.get("device");
  if (device == nullptr) {
    *message = path + ": missing 'device'";
    return false;
  }
  if (!device->is(json::Value::Type::String)) {
    *message = path + ".device: expected a string";
    return false;
  }
  const std::optional<DeviceKind> parsed_device = device_from_name(device->text);
  if (!parsed_device.has_value()) {
    *message = path + ".device: expected \"keyboard\", \"gamepad\" or \"touch\"";
    return false;
  }
  out->binding.device = *parsed_device;

  const json::Value* code = value.get("code");
  if (code == nullptr) {
    *message = path + ": missing 'code'";
    return false;
  }
  std::int64_t number = 0;
  if (!read_integer(*code, 0,
                    static_cast<std::int64_t>(std::numeric_limits<std::uint32_t>::max()),
                    path + ".code", &number, message)) {
    return false;
  }
  out->binding.code = static_cast<std::uint32_t>(number);

  const json::Value* modifiers = value.get("modifiers");
  if (modifiers == nullptr) {
    *message = path + ": missing 'modifiers'";
    return false;
  }
  if (!read_integer(*modifiers, 0, 255, path + ".modifiers", &number, message)) return false;
  out->binding.modifiers = static_cast<std::uint8_t>(number);
  return true;
}

InputSettingsParseResult parse_failure(InputSettingsError error, std::string message) {
  InputSettingsParseResult result;
  result.error = error;
  result.message = std::move(message);
  return result;
}

InputSettingsParseResult parse_success(InputSettings&& settings) {
  InputSettingsParseResult result;
  result.settings = std::move(settings);
  return result;
}

double linear_channel(std::uint8_t channel) {
  const double value = static_cast<double>(channel) / 255.0;
  return value <= 0.04045 ? value / 12.92 : std::pow((value + 0.055) / 1.055, 2.4);
}

}  // namespace

std::int32_t clamp_animation_ms(std::int32_t base_ms, MotionPreference preference) {
  const std::int32_t clamped = std::max<std::int32_t>(base_ms, 0);
  return preference == MotionPreference::Reduced ? 0 : clamped;
}

PaletteTokens palette_tokens(Palette palette) {
  const std::size_t index = static_cast<std::size_t>(palette);
  return index < kPaletteCount ? kPalettes[index] : kPalettes[0];
}

double relative_luminance(const Rgba& color) {
  return 0.2126 * linear_channel(color.r) + 0.7152 * linear_channel(color.g) +
         0.0722 * linear_channel(color.b);
}

double contrast_ratio(const Rgba& a, const Rgba& b) {
  const double first = relative_luminance(a);
  const double second = relative_luminance(b);
  const double lighter = std::max(first, second);
  const double darker = std::min(first, second);
  return (lighter + 0.05) / (darker + 0.05);
}

std::optional<Binding> InputSettings::binding(std::uint32_t action, std::size_t slot) const {
  if (action >= kActionCount || slot >= kMaxBindingsPerAction) return std::nullopt;
  return slots_[action][slot];
}

std::vector<Binding> InputSettings::bindings(std::uint32_t action) const {
  std::vector<Binding> result;
  if (action >= kActionCount) return result;
  for (const std::optional<Binding>& slot : slots_[action]) {
    if (slot.has_value()) result.push_back(*slot);
  }
  return result;
}

std::optional<std::uint32_t> InputSettings::action_for(const Binding& binding) const {
  for (std::size_t action = 0; action < kActionCount; ++action) {
    for (const std::optional<Binding>& slot : slots_[action]) {
      if (slot.has_value() && *slot == binding) {
        return static_cast<std::uint32_t>(action);
      }
    }
  }
  return std::nullopt;
}

bool InputSettings::valid_device(DeviceKind device) {
  return device == DeviceKind::Keyboard || device == DeviceKind::Gamepad ||
         device == DeviceKind::Touch;
}

InputSettingsResult InputSettings::rebind(std::uint32_t action,
                                          const std::vector<Binding>& bindings) {
  if (action >= kActionCount) {
    return InputSettingsResult{InputSettingsError::invalid_action,
                               std::string("action ") + std::to_string(action) +
                                   " is outside 0..255"};
  }
  if (bindings.size() > kMaxBindingsPerAction) {
    return InputSettingsResult{InputSettingsError::invalid_value,
                               std::string("action ") + std::to_string(action) +
                                   " cannot hold more than two bindings"};
  }
  for (std::size_t i = 0; i < bindings.size(); ++i) {
    if (!valid_device(bindings[i].device)) {
      return InputSettingsResult{InputSettingsError::invalid_value,
                                 std::string("action ") + std::to_string(action) +
                                     " names an unknown device"};
    }
    for (std::size_t j = 0; j < i; ++j) {
      if (bindings[i] == bindings[j]) {
        return InputSettingsResult{InputSettingsError::duplicate_binding,
                                   std::string("action ") + std::to_string(action) +
                                       " repeats the same binding"};
      }
    }
  }
  for (std::size_t i = 0; i < bindings.size(); ++i) {
    for (std::size_t other = 0; other < kActionCount; ++other) {
      if (other == action) continue;
      for (const std::optional<Binding>& slot : slots_[other]) {
        if (slot.has_value() && *slot == bindings[i]) {
          return InputSettingsResult{
              InputSettingsError::duplicate_binding,
              std::string("binding is already assigned to action ") + std::to_string(other)};
        }
      }
    }
  }

  SlotArray replacement{};
  for (std::size_t i = 0; i < bindings.size(); ++i) replacement[i] = bindings[i];
  slots_[action] = replacement;
  return {};
}

InputSettingsResult InputSettings::clear_binding(std::uint32_t action, std::size_t slot) {
  if (action >= kActionCount) {
    return InputSettingsResult{InputSettingsError::invalid_action,
                               std::string("action ") + std::to_string(action) +
                                   " is outside 0..255"};
  }
  if (slot >= kMaxBindingsPerAction) {
    return InputSettingsResult{InputSettingsError::invalid_slot,
                               std::string("slot ") + std::to_string(slot) +
                                   " is outside 0..1"};
  }

  SlotArray& slots = slots_[action];
  slots[slot].reset();
  if (slot == 0 && slots[1].has_value()) {
    slots[0] = slots[1];
    slots[1].reset();
  }
  return {};
}

std::int32_t InputSettings::clamp_animation_ms(std::int32_t base_ms) const {
  return poko::studio::clamp_animation_ms(base_ms, motion_);
}

void InputSettings::set_font_scale(std::int32_t percent) {
  font_scale_percent_ = std::clamp(percent, kMinFontScalePercent, kMaxFontScalePercent);
}

std::string InputSettings::to_json() const {
  std::string out;
  out += "{\"version\":1,\"motion\":\"";
  out += motion_name(motion_);
  out += "\",\"palette\":\"";
  out += palette_name(palette_);
  out += "\",\"font_scale\":";
  out += std::to_string(font_scale_percent_);
  out += ",\"bindings\":[";

  bool first = true;
  for (std::size_t action = 0; action < kActionCount; ++action) {
    for (const std::optional<Binding>& slot : slots_[action]) {
      if (!slot.has_value()) continue;
      if (!first) out += ',';
      first = false;
      out += "{\"action\":";
      out += std::to_string(action);
      out += ",\"device\":\"";
      out += device_name(slot->device);
      out += "\",\"code\":";
      out += std::to_string(slot->code);
      out += ",\"modifiers\":";
      out += std::to_string(static_cast<unsigned int>(slot->modifiers));
      out += '}';
    }
  }

  out += "]}";
  return out;
}

InputSettingsParseResult InputSettings::from_json(std::string_view text) {
  const char* data = text.empty() ? "" : text.data();
  json::Value root;
  std::string parse_error;
  json::Parser parser(data, text.size());
  if (!parser.parse(&root, &parse_error)) {
    return parse_failure(InputSettingsError::malformed_json, "invalid JSON: " + parse_error);
  }
  if (!root.is(json::Value::Type::Object)) {
    return parse_failure(InputSettingsError::invalid_value, "root: expected an object");
  }

  InputSettings settings;
  for (const auto& member : root.members) {
    const std::string& key = member.first;
    const json::Value& value = member.second;

    if (key == "version") {
      if (!value.is(json::Value::Type::Number) || !is_integer(value.number) ||
          value.number != 1.0) {
        return parse_failure(InputSettingsError::invalid_value,
                             "version: only version 1 is supported");
      }
    } else if (key == "motion") {
      if (!value.is(json::Value::Type::String)) {
        return parse_failure(InputSettingsError::invalid_value,
                             "motion: expected a string");
      }
      const std::optional<MotionPreference> parsed = motion_from_name(value.text);
      if (!parsed.has_value()) {
        return parse_failure(InputSettingsError::invalid_value,
                             "motion: expected \"full\" or \"reduced\"");
      }
      settings.set_motion(*parsed);
    } else if (key == "palette") {
      if (!value.is(json::Value::Type::String)) {
        return parse_failure(InputSettingsError::invalid_value,
                             "palette: expected a string");
      }
      const std::optional<Palette> parsed = palette_from_name(value.text);
      if (!parsed.has_value()) {
        return parse_failure(InputSettingsError::invalid_value, "palette: unknown palette");
      }
      settings.set_palette(*parsed);
    } else if (key == "font_scale") {
      std::int64_t percent = 0;
      std::string message;
      if (!read_integer(value, InputSettings::kMinFontScalePercent,
                        InputSettings::kMaxFontScalePercent, "font_scale", &percent,
                        &message)) {
        return parse_failure(InputSettingsError::invalid_value, std::move(message));
      }
      settings.set_font_scale(static_cast<std::int32_t>(percent));
    } else if (key == "bindings") {
      if (!value.is(json::Value::Type::Array)) {
        return parse_failure(InputSettingsError::invalid_value,
                             "bindings: expected an array");
      }
      for (std::size_t i = 0; i < value.items.size(); ++i) {
        const std::string path = "bindings[" + std::to_string(i) + "]";
        ParsedBinding parsed_binding;
        InputSettingsError binding_error = InputSettingsError::invalid_value;
        std::string message;
        if (!parse_binding(value.items[i], path, &parsed_binding, &binding_error, &message)) {
          return parse_failure(binding_error, std::move(message));
        }

        std::vector<Binding> current = settings.bindings(parsed_binding.action);
        if (current.size() >= InputSettings::kMaxBindingsPerAction) {
          return parse_failure(InputSettingsError::invalid_value,
                               path + ": action has more than two bindings");
        }
        current.push_back(parsed_binding.binding);
        const InputSettingsResult applied = settings.rebind(parsed_binding.action, current);
        if (!applied.ok()) {
          return parse_failure(applied.error, path + ": " + applied.message);
        }
      }
    }
  }

  return parse_success(std::move(settings));
}

}  // namespace poko::studio
