#pragma once

#include "poko/studio/ui_a11y.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace poko::studio {

// LOC-09: Windows UI Automation mapping. The accessibility tree already carries
// roles, names, bounds and interaction flags; this pass fixes how each role is
// reported through UIA so the shell's provider and the tests agree on the exact
// control type ids, patterns and integer rectangles. The numeric ids are the
// Windows SDK's `UIA_*ControlTypeId` and `UIA_*PatternId` values; the Windows
// adapter header pins them with static_asserts, so a drift fails the build.
//
// The provider object itself (IRawElementProviderSimple, WM_GETOBJECT,
// IRawElementProviderFragment navigation) belongs to the shell that owns the
// HWND; this module is the shared contract between the tree and that provider.
// A node keeps its accessibility role, name, description, value binding and
// visibility expression unchanged, and its layout box is converted with
// `uia_rect` (rounded to whole pixels, negative widths/heights collapsed to an
// empty rectangle at the origin edge, non-finite boxes reported as zeros).
//
// Patterns follow the role: Button/Tab/ListItem expose Invoke, Checkbox
// Toggle, Radio and Tab SelectionItem, TextField Value, Slider and ScrollBar
// RangeValue, ComboBox ExpandCollapse+Value+Selection, ScrollBar and containers
// Scroll/Selection as listed in `uia_patterns`. A role outside the enum is
// reported as the Custom control type with no patterns.

enum class UiaPattern : std::uint32_t {
  none = 0,
  invoke = 1u << 0,
  toggle = 1u << 1,
  selection_item = 1u << 2,
  expand_collapse = 1u << 3,
  value = 1u << 4,
  range_value = 1u << 5,
  scroll = 1u << 6,
  selection = 1u << 7,
  window = 1u << 8,
  text = 1u << 9,
};

[[nodiscard]] constexpr std::uint32_t operator|(UiaPattern a, UiaPattern b) {
  return static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b);
}

[[nodiscard]] constexpr std::uint32_t operator|(std::uint32_t mask, UiaPattern pattern) {
  return mask | static_cast<std::uint32_t>(pattern);
}

[[nodiscard]] constexpr bool has_pattern(std::uint32_t mask, UiaPattern pattern) {
  return (mask & static_cast<std::uint32_t>(pattern)) != 0;
}

// UIA_*ControlTypeId for the role; 50025 (Custom) outside the enum.
[[nodiscard]] constexpr std::int32_t uia_control_type_id(A11yRole role) {
  switch (role) {
    case A11yRole::Group:
      return 50026;
    case A11yRole::Text:
      return 50020;
    case A11yRole::Button:
      return 50000;
    case A11yRole::Checkbox:
      return 50002;
    case A11yRole::Radio:
      return 50013;
    case A11yRole::ComboBox:
      return 50003;
    case A11yRole::Slider:
      return 50015;
    case A11yRole::ProgressBar:
      return 50012;
    case A11yRole::ScrollBar:
      return 50014;
    case A11yRole::List:
      return 50008;
    case A11yRole::ListItem:
      return 50007;
    case A11yRole::Grid:
      return 50028;
    case A11yRole::TabList:
      return 50018;
    case A11yRole::Tab:
      return 50019;
    case A11yRole::Tooltip:
      return 50022;
    case A11yRole::Dialog:
    case A11yRole::Window:
      return 50032;
    case A11yRole::TitleBar:
      return 50037;
    case A11yRole::TextField:
      return 50004;
    case A11yRole::MenuBar:
      return 50010;
    case A11yRole::Menu:
      return 50009;
    case A11yRole::Pane:
      return 50033;
    case A11yRole::Image:
      return 50006;
    case A11yRole::RichText:
      return 50030;
  }
  return 50025;
}

// UIA_*PatternId for one pattern; 0 (UIA_InvalidPatternId) when `pattern` is
// not exactly one known bit.
[[nodiscard]] constexpr std::int32_t uia_pattern_id(UiaPattern pattern) {
  switch (pattern) {
    case UiaPattern::invoke:
      return 10000;
    case UiaPattern::selection:
      return 10001;
    case UiaPattern::value:
      return 10002;
    case UiaPattern::range_value:
      return 10003;
    case UiaPattern::scroll:
      return 10004;
    case UiaPattern::expand_collapse:
      return 10005;
    case UiaPattern::window:
      return 10009;
    case UiaPattern::selection_item:
      return 10010;
    case UiaPattern::text:
      return 10014;
    case UiaPattern::toggle:
      return 10015;
    default:
      return 0;
  }
}

// Bit mask of `UiaPattern` values the role's element exposes.
[[nodiscard]] constexpr std::uint32_t uia_patterns(A11yRole role) {
  switch (role) {
    case A11yRole::Group:
    case A11yRole::TitleBar:
    case A11yRole::MenuBar:
    case A11yRole::Pane:
    case A11yRole::Image:
      return static_cast<std::uint32_t>(UiaPattern::none);
    case A11yRole::Text:
    case A11yRole::Tooltip:
      return static_cast<std::uint32_t>(UiaPattern::text);
    case A11yRole::Button:
      return static_cast<std::uint32_t>(UiaPattern::invoke);
    case A11yRole::Checkbox:
      return static_cast<std::uint32_t>(UiaPattern::toggle);
    case A11yRole::Radio:
      return static_cast<std::uint32_t>(UiaPattern::selection_item);
    case A11yRole::ComboBox:
      return UiaPattern::expand_collapse | UiaPattern::value | UiaPattern::selection;
    case A11yRole::Slider:
    case A11yRole::ProgressBar:
      return static_cast<std::uint32_t>(UiaPattern::range_value);
    case A11yRole::ScrollBar:
      return UiaPattern::range_value | UiaPattern::scroll;
    case A11yRole::List:
      return UiaPattern::selection | UiaPattern::scroll;
    case A11yRole::ListItem:
    case A11yRole::Tab:
      return UiaPattern::selection_item | UiaPattern::invoke;
    case A11yRole::Grid:
      return UiaPattern::selection | UiaPattern::scroll;
    case A11yRole::TabList:
      return static_cast<std::uint32_t>(UiaPattern::selection);
    case A11yRole::Dialog:
    case A11yRole::Window:
      return static_cast<std::uint32_t>(UiaPattern::window);
    case A11yRole::TextField:
      return UiaPattern::value | UiaPattern::text;
    case A11yRole::Menu:
      return static_cast<std::uint32_t>(UiaPattern::expand_collapse);
    case A11yRole::RichText:
      return UiaPattern::text | UiaPattern::value;
  }
  return static_cast<std::uint32_t>(UiaPattern::none);
}

// Stable pattern name for a single-bit mask, "" for none or several bits.
[[nodiscard]] const char* uia_pattern_name(std::uint32_t mask);

// Whole-pixel bounds as UIA reports them, matching RECT's left/top/right/bottom
// layout. `right` is `x + w` and `bottom` is `y + h`, clamped so an inverted or
// negative extent becomes empty at its leading edge.
struct UiaRect {
  std::int32_t left = 0;
  std::int32_t top = 0;
  std::int32_t right = 0;
  std::int32_t bottom = 0;

  [[nodiscard]] bool operator==(const UiaRect&) const = default;
};

[[nodiscard]] UiaRect uia_rect(LayoutRect bounds);

struct UiaElement {
  std::string id;
  A11yRole role = A11yRole::Group;
  std::int32_t control_type = 0;
  std::uint32_t patterns = 0;
  std::string name;
  std::string help_text;
  std::string value;
  std::string visible;
  UiaRect bounds{};
  bool focusable = false;
  bool interactive = false;
  std::vector<UiaElement> children;

  [[nodiscard]] bool operator==(const UiaElement&) const = default;
};

struct UiaTree {
  std::optional<UiaElement> root;
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
};

// Maps an accessibility tree onto UIA elements, keeping document pre-order.
[[nodiscard]] UiaTree build_uia_tree(const A11yTree& tree);

// Solves the document and maps it in one step, sharing `build_a11y_tree`.
[[nodiscard]] UiaTree build_uia_tree(const Node& root, LayoutRect viewport);

}  // namespace poko::studio
