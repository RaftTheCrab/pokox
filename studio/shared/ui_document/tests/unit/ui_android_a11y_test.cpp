// LOC-10: Android AccessibilityNodeInfo mapping contract.
#include "poko/studio/ui_android_a11y.hpp"

#include <array>
#include <cstdio>
#include <limits>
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

using poko::studio::A11yNode;
using poko::studio::A11yRole;
using poko::studio::A11yTree;
using poko::studio::AndroidA11yAction;
using poko::studio::LayoutError;
using poko::studio::LayoutErrorCode;
using poko::studio::android_a11y_class_name;
using poko::studio::android_a11y_rect;
using poko::studio::android_a11y_role_actions;
using poko::studio::build_android_a11y_tree;
using poko::studio::has_android_a11y_action;

void role_mapping() {
  struct Expected {
    A11yRole role;
    std::string_view class_name;
  };
  constexpr std::array expected{
      Expected{A11yRole::Group, "android.view.ViewGroup"},
      Expected{A11yRole::Text, "android.widget.TextView"},
      Expected{A11yRole::Button, "android.widget.Button"},
      Expected{A11yRole::Checkbox, "android.widget.CheckBox"},
      Expected{A11yRole::Radio, "android.widget.RadioButton"},
      Expected{A11yRole::ComboBox, "android.widget.Spinner"},
      Expected{A11yRole::Slider, "android.widget.SeekBar"},
      Expected{A11yRole::ProgressBar, "android.widget.ProgressBar"},
      Expected{A11yRole::ScrollBar, "android.widget.ScrollView"},
      Expected{A11yRole::List, "android.widget.ListView"},
      Expected{A11yRole::ListItem, "android.view.View"},
      Expected{A11yRole::Grid, "android.widget.GridView"},
      Expected{A11yRole::TabList, "android.widget.TabWidget"},
      Expected{A11yRole::Tab, "android.view.View"},
      Expected{A11yRole::Tooltip, "android.widget.TextView"},
      Expected{A11yRole::Dialog, "android.app.Dialog"},
      Expected{A11yRole::Window, "android.view.ViewGroup"},
      Expected{A11yRole::TitleBar, "android.view.ViewGroup"},
      Expected{A11yRole::TextField, "android.widget.EditText"},
      Expected{A11yRole::MenuBar, "android.widget.ListPopupWindow"},
      Expected{A11yRole::Menu, "android.widget.ListPopupWindow"},
      Expected{A11yRole::Pane, "android.view.ViewGroup"},
      Expected{A11yRole::Image, "android.widget.ImageView"},
      Expected{A11yRole::RichText, "android.widget.TextView"},
  };
  for (const auto& item : expected) {
    CHECK(android_a11y_class_name(item.role) == item.class_name);
  }
}

void action_mapping() {
  CHECK(has_android_a11y_action(android_a11y_role_actions(A11yRole::Button),
                                AndroidA11yAction::click));
  const auto combo = android_a11y_role_actions(A11yRole::ComboBox);
  CHECK(has_android_a11y_action(combo, AndroidA11yAction::click));
  CHECK(has_android_a11y_action(combo, AndroidA11yAction::expand));
  CHECK(has_android_a11y_action(combo, AndroidA11yAction::collapse));
  CHECK(has_android_a11y_action(combo, AndroidA11yAction::select));
  CHECK(has_android_a11y_action(
      android_a11y_role_actions(A11yRole::TextField),
      AndroidA11yAction::set_text));
  CHECK(has_android_a11y_action(
      android_a11y_role_actions(A11yRole::Slider),
      AndroidA11yAction::set_progress));
  const auto list = android_a11y_role_actions(A11yRole::List);
  CHECK(has_android_a11y_action(list, AndroidA11yAction::scroll_forward));
  CHECK(has_android_a11y_action(list, AndroidA11yAction::scroll_backward));
  CHECK(android_a11y_role_actions(A11yRole::Text) == 0);
}

void bounds_mapping() {
  CHECK(android_a11y_rect({1.25, 2.5, 10.0, 20.0}, 2.0) ==
        (poko::studio::AndroidA11yRect{3, 5, 23, 45}));
  CHECK(android_a11y_rect({4.0, 5.0, -9.0, -8.0}) ==
        (poko::studio::AndroidA11yRect{4, 5, 4, 5}));
  CHECK(android_a11y_rect(
            {std::numeric_limits<double>::infinity(), 0, 1, 1}) ==
        poko::studio::AndroidA11yRect{});
  CHECK(android_a11y_rect({0, 0, 1, 1}, 0.0) ==
        poko::studio::AndroidA11yRect{});
}

void tree_mapping() {
  A11yNode root;
  root.id = "root";
  root.role = A11yRole::Window;
  root.name = "PokoX";
  root.description = "Game window";
  root.bounds = {0, 0, 320, 180};

  A11yNode button;
  button.id = "play";
  button.role = A11yRole::Button;
  button.name = "Play";
  button.description = "Start the selected game";
  button.bounds = {10, 20, 80, 44};
  button.focusable = true;
  button.interactive = true;

  A11yNode text;
  text.id = "status";
  text.role = A11yRole::Text;
  text.name = "Ready";
  text.value = "@state.status";
  text.visible = "@state.online";
  text.bounds = {10, 72, 120, 24};

  root.children = {button, text};
  A11yTree source;
  source.root = root;

  const auto tree = build_android_a11y_tree(source, 2.0);
  CHECK(tree.ok());
  CHECK(tree.nodes.size() == 3);
  CHECK(tree.find(-1) == nullptr);
  CHECK(tree.find(3) == nullptr);

  const auto* mapped_root = tree.find(0);
  CHECK(mapped_root != nullptr);
  CHECK(mapped_root && mapped_root->source_id == "root");
  CHECK(mapped_root && mapped_root->parent_virtual_id == -1);
  CHECK(mapped_root && mapped_root->children.size() == 2);
  CHECK(mapped_root && mapped_root->children[0] == 1);
  CHECK(mapped_root && mapped_root->children[1] == 2);

  const auto* mapped_button = tree.find(1);
  CHECK(mapped_button && mapped_button->parent_virtual_id == 0);
  CHECK(mapped_button && mapped_button->class_name == "android.widget.Button");
  CHECK(mapped_button && mapped_button->text == "Play");
  CHECK(mapped_button &&
        mapped_button->content_description == "Start the selected game");
  CHECK(mapped_button && mapped_button->bounds ==
                             (poko::studio::AndroidA11yRect{20, 40, 180, 128}));
  CHECK(mapped_button && mapped_button->focusable);
  CHECK(mapped_button && mapped_button->interactive);
  CHECK(mapped_button && mapped_button->clickable);
  CHECK(mapped_button && has_android_a11y_action(
                             mapped_button->actions,
                             AndroidA11yAction::focus));
  CHECK(mapped_button && has_android_a11y_action(
                             mapped_button->actions,
                             AndroidA11yAction::clear_focus));
  CHECK(mapped_button && has_android_a11y_action(
                             mapped_button->actions,
                             AndroidA11yAction::click));

  const auto* mapped_text = tree.find(2);
  CHECK(mapped_text && mapped_text->value == "@state.status");
  CHECK(mapped_text && mapped_text->visible == "@state.online");
  CHECK(mapped_text && mapped_text->actions == 0);
}

void error_mapping() {
  A11yTree source;
  source.error = LayoutError{LayoutErrorCode::unknown_node, "root", "missing"};
  const auto tree = build_android_a11y_tree(source);
  CHECK(!tree.ok());
  CHECK(tree.nodes.empty());
  CHECK(tree.error.has_value());
  CHECK(tree.error && tree.error->code == LayoutErrorCode::unknown_node);
  CHECK(tree.error && tree.error->path == "root");
  CHECK(tree.error && tree.error->detail == "missing");
}

}  // namespace

int main() {
  role_mapping();
  action_mapping();
  bounds_mapping();
  tree_mapping();
  error_mapping();
  if (failures == 0) {
    std::puts("LOC-10 Android accessibility mapping checks passed");
  }
  return failures == 0 ? 0 : 1;
}
