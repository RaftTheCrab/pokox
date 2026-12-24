#include "poko/studio/ui_a11y.hpp"

#include <iterator>
#include <unordered_map>

namespace poko::studio {
namespace {

constexpr const char* kRoleNames[] = {
    "Group",     "Text",        "Button",    "Checkbox",  "Radio",    "ComboBox",
    "Slider",    "ProgressBar", "ScrollBar", "List",      "ListItem", "Grid",
    "TabList",   "Tab",         "Tooltip",   "Dialog",    "Window",   "TitleBar",
    "TextField", "MenuBar",     "Menu",      "Pane",      "Image",    "RichText",
};

using BoundsMap = std::unordered_map<const Node*, LayoutRect>;

[[nodiscard]] bool is_interactive_type(NodeType type) {
  switch (type) {
    case NodeType::BevelButton:
    case NodeType::GlossInput:
    case NodeType::Checkbox:
    case NodeType::Radio:
    case NodeType::ComboBox:
    case NodeType::Slider:
    case NodeType::Scrollbar:
    case NodeType::TabStrip:
    case NodeType::ListView:
    case NodeType::InventoryGrid:
    case NodeType::SplitPane:
    case NodeType::ColorPicker:
    case NodeType::FilePicker:
    case NodeType::VideoSurface:
    case NodeType::TreeView:
    case NodeType::MenuBar:
    case NodeType::Carousel:
      return true;
    default:
      return false;
  }
}

[[nodiscard]] A11yRole role_of(NodeType type) {
  switch (type) {
    case NodeType::Panel:
      return A11yRole::Group;
    case NodeType::Label:
      return A11yRole::Text;
    case NodeType::Image:
      return A11yRole::Image;
    case NodeType::BevelButton:
      return A11yRole::Button;
    case NodeType::GlossInput:
      return A11yRole::TextField;
    case NodeType::Checkbox:
      return A11yRole::Checkbox;
    case NodeType::Radio:
      return A11yRole::Radio;
    case NodeType::ComboBox:
      return A11yRole::ComboBox;
    case NodeType::Slider:
      return A11yRole::Slider;
    case NodeType::ProgressBar:
      return A11yRole::ProgressBar;
    case NodeType::Scrollbar:
      return A11yRole::ScrollBar;
    case NodeType::ListView:
      return A11yRole::List;
    case NodeType::InventoryGrid:
      return A11yRole::Grid;
    case NodeType::TabStrip:
      return A11yRole::TabList;
    case NodeType::Tooltip:
      return A11yRole::Tooltip;
    case NodeType::Dialog:
      return A11yRole::Dialog;
    case NodeType::WindowFrame:
      return A11yRole::Window;
    case NodeType::TitleBar:
      return A11yRole::TitleBar;
    case NodeType::RichText:
      return A11yRole::RichText;
    case NodeType::TreeView:
      return A11yRole::List;
    case NodeType::MenuBar:
      return A11yRole::MenuBar;
    case NodeType::SplitPane:
      return A11yRole::Pane;
    case NodeType::Carousel:
      return A11yRole::Group;
    case NodeType::ColorPicker:
      return A11yRole::Button;
    case NodeType::FilePicker:
      return A11yRole::Button;
    case NodeType::Graph:
      return A11yRole::Image;
    case NodeType::VideoSurface:
      return A11yRole::Image;
    case NodeType::ToastArea:
      return A11yRole::Group;
  }
  return A11yRole::Group;
}

[[nodiscard]] std::string accessible_name(const Node& node) {
  if (!node.text.empty()) return node.text;
  if (!node.bind.empty()) return node.bind;
  return is_interactive_type(node.type) ? a11y_role_name(role_of(node.type)) : std::string{};
}

[[nodiscard]] bool has_interactive_descendant(const Node& node) {
  for (const Node& child : node.children) {
    if (is_interactive_type(child.type) || has_interactive_descendant(child)) return true;
  }
  return false;
}

[[nodiscard]] bool is_collapsible(const Node& node) {
  return node.type == NodeType::Panel && node.text.empty() && node.bind.empty() &&
         node.visible.empty() && !has_interactive_descendant(node);
}

[[nodiscard]] LayoutRect lookup_bounds(const BoundsMap& bounds, const Node& node) {
  const auto found = bounds.find(&node);
  return found != bounds.end() ? found->second : LayoutRect{};
}

void append_children(const Node& parent, const BoundsMap& bounds, std::vector<A11yNode>& out);

[[nodiscard]] A11yNode make_node(const Node& node, const BoundsMap& bounds) {
  A11yNode out;
  out.id = node.id;
  out.role = role_of(node.type);
  out.name = accessible_name(node);
  out.bounds = lookup_bounds(bounds, node);
  out.interactive = is_interactive_type(node.type);
  out.focusable = out.interactive;
  out.value = node.bind_two_way;
  out.visible = node.visible;
  out.children.reserve(node.children.size());
  append_children(node, bounds, out.children);
  return out;
}

void append_node(const Node& node, const BoundsMap& bounds, std::vector<A11yNode>& out) {
  if (is_collapsible(node)) {
    append_children(node, bounds, out);
    return;
  }
  out.push_back(make_node(node, bounds));
}

void append_children(const Node& parent, const BoundsMap& bounds, std::vector<A11yNode>& out) {
  for (const Node& child : parent.children) append_node(child, bounds, out);
}

[[nodiscard]] std::size_t count_interactive(const A11yNode& node) {
  std::size_t count = node.interactive ? 1 : 0;
  for (const A11yNode& child : node.children) count += count_interactive(child);
  return count;
}

}  // namespace

A11yTree build_a11y_tree(const Node& root, LayoutRect viewport) {
  A11yTree tree;
  const LayoutResult layout = solve_layout(root, viewport);
  if (!layout.ok()) {
    tree.error = layout.error;
    return tree;
  }

  BoundsMap bounds;
  bounds.reserve(layout.nodes.size());
  for (const LayoutEntry& entry : layout.nodes) {
    if (entry.node != nullptr) bounds.emplace(entry.node, entry.bounds);
  }

  tree.root = make_node(root, bounds);
  return tree;
}

const char* a11y_role_name(A11yRole role) {
  const auto index = static_cast<std::size_t>(role);
  return index < std::size(kRoleNames) ? kRoleNames[index] : "";
}

std::size_t interactive_count(const A11yTree& tree) {
  return tree.root.has_value() ? count_interactive(*tree.root) : 0;
}

}  // namespace poko::studio
