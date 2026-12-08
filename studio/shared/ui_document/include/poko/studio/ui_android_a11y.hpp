#pragma once

#include "poko/studio/ui_a11y.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace poko::studio {

// LOC-10: platform-neutral contract for Android AccessibilityNodeInfo. The
// Android View.AccessibilityDelegate converts these records into framework
// nodes; keeping the role/action/bounds mapping here makes it testable on every
// host and prevents the Kotlin shell from interpreting `.ui.json` itself.
enum class AndroidA11yAction : std::uint32_t {
  none = 0,
  focus = 1u << 0,
  clear_focus = 1u << 1,
  click = 1u << 2,
  set_text = 1u << 3,
  set_progress = 1u << 4,
  scroll_forward = 1u << 5,
  scroll_backward = 1u << 6,
  expand = 1u << 7,
  collapse = 1u << 8,
  select = 1u << 9,
};

[[nodiscard]] constexpr std::uint32_t operator|(AndroidA11yAction a,
                                                AndroidA11yAction b) {
  return static_cast<std::uint32_t>(a) | static_cast<std::uint32_t>(b);
}

[[nodiscard]] constexpr std::uint32_t operator|(std::uint32_t mask,
                                                AndroidA11yAction action) {
  return mask | static_cast<std::uint32_t>(action);
}

[[nodiscard]] constexpr bool has_android_a11y_action(
    std::uint32_t mask, AndroidA11yAction action) {
  return (mask & static_cast<std::uint32_t>(action)) != 0;
}

// Fully-qualified Android widget class reported by AccessibilityNodeInfo.
[[nodiscard]] constexpr const char* android_a11y_class_name(A11yRole role) {
  switch (role) {
    case A11yRole::Group:
    case A11yRole::Pane:
    case A11yRole::TitleBar:
      return "android.view.ViewGroup";
    case A11yRole::Text:
    case A11yRole::Tooltip:
    case A11yRole::RichText:
      return "android.widget.TextView";
    case A11yRole::Button:
      return "android.widget.Button";
    case A11yRole::Checkbox:
      return "android.widget.CheckBox";
    case A11yRole::Radio:
      return "android.widget.RadioButton";
    case A11yRole::ComboBox:
      return "android.widget.Spinner";
    case A11yRole::Slider:
      return "android.widget.SeekBar";
    case A11yRole::ProgressBar:
      return "android.widget.ProgressBar";
    case A11yRole::ScrollBar:
      return "android.widget.ScrollView";
    case A11yRole::List:
      return "android.widget.ListView";
    case A11yRole::ListItem:
      return "android.view.View";
    case A11yRole::Grid:
      return "android.widget.GridView";
    case A11yRole::TabList:
      return "android.widget.TabWidget";
    case A11yRole::Tab:
      return "android.view.View";
    case A11yRole::Dialog:
      return "android.app.Dialog";
    case A11yRole::Window:
      return "android.view.ViewGroup";
    case A11yRole::TextField:
      return "android.widget.EditText";
    case A11yRole::MenuBar:
    case A11yRole::Menu:
      return "android.widget.ListPopupWindow";
    case A11yRole::Image:
      return "android.widget.ImageView";
  }
  return "android.view.View";
}

// Framework actions supported by a role. Focus actions are added only when the
// source node is focusable; click is added only when it is interactive.
[[nodiscard]] constexpr std::uint32_t android_a11y_role_actions(A11yRole role) {
  switch (role) {
    case A11yRole::Checkbox:
    case A11yRole::Radio:
    case A11yRole::Button:
    case A11yRole::ListItem:
    case A11yRole::Tab:
      return static_cast<std::uint32_t>(AndroidA11yAction::click);
    case A11yRole::ComboBox:
      return AndroidA11yAction::click | AndroidA11yAction::expand |
             AndroidA11yAction::collapse | AndroidA11yAction::select;
    case A11yRole::Slider:
      return static_cast<std::uint32_t>(AndroidA11yAction::set_progress);
    case A11yRole::ScrollBar:
    case A11yRole::List:
    case A11yRole::Grid:
      return AndroidA11yAction::scroll_forward |
             AndroidA11yAction::scroll_backward;
    case A11yRole::TabList:
      return static_cast<std::uint32_t>(AndroidA11yAction::select);
    case A11yRole::TextField:
      return static_cast<std::uint32_t>(AndroidA11yAction::set_text);
    default:
      return static_cast<std::uint32_t>(AndroidA11yAction::none);
  }
}

struct AndroidA11yRect {
  std::int32_t left = 0;
  std::int32_t top = 0;
  std::int32_t right = 0;
  std::int32_t bottom = 0;

  [[nodiscard]] bool operator==(const AndroidA11yRect&) const = default;
};

[[nodiscard]] AndroidA11yRect android_a11y_rect(LayoutRect bounds,
                                                double density = 1.0);

struct AndroidA11yNode {
  std::int32_t virtual_id = 0;
  std::int32_t parent_virtual_id = -1;
  std::string source_id;
  A11yRole role = A11yRole::Group;
  std::string class_name;
  std::string text;
  std::string content_description;
  std::string value;
  std::string visible;
  AndroidA11yRect bounds{};
  std::uint32_t actions = 0;
  bool focusable = false;
  bool interactive = false;
  bool clickable = false;
  bool checkable = false;
  bool editable = false;
  bool scrollable = false;
  bool selected = false;
  std::vector<std::int32_t> children;

  [[nodiscard]] bool operator==(const AndroidA11yNode&) const = default;
};

struct AndroidA11yTree {
  std::vector<AndroidA11yNode> nodes;
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
  [[nodiscard]] const AndroidA11yNode* find(std::int32_t virtual_id) const;
};

// Maps the shared tree to stable pre-order virtual ids. Root is id 0; children
// retain document order and store parent/child ids for provider navigation.
[[nodiscard]] AndroidA11yTree build_android_a11y_tree(const A11yTree& tree,
                                                      double density = 1.0);
[[nodiscard]] AndroidA11yTree build_android_a11y_tree(
    const Node& root, LayoutRect viewport, double density = 1.0);

}  // namespace poko::studio

// Header-inline implementation keeps the adapter available to the Android JNI
// target before that target owns a dedicated CMake source list.
#include "poko/studio/ui_android_a11y.inl"
