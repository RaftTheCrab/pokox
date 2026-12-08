#pragma once

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace poko::studio {
namespace android_a11y_detail {

[[nodiscard]] inline std::int32_t to_pixel(double value) {
  if (!std::isfinite(value)) return 0;
  if (value <= static_cast<double>(std::numeric_limits<std::int32_t>::min())) {
    return std::numeric_limits<std::int32_t>::min();
  }
  if (value >= static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
    return std::numeric_limits<std::int32_t>::max();
  }
  return static_cast<std::int32_t>(std::lround(value));
}

[[nodiscard]] inline bool is_checkable(A11yRole role) {
  return role == A11yRole::Checkbox || role == A11yRole::Radio;
}

[[nodiscard]] inline bool is_scrollable(A11yRole role) {
  return role == A11yRole::ScrollBar || role == A11yRole::List ||
         role == A11yRole::Grid;
}

inline std::int32_t append_node(const A11yNode& source,
                                std::int32_t parent_id,
                                double density,
                                AndroidA11yTree& out) {
  const auto virtual_id = static_cast<std::int32_t>(out.nodes.size());

  AndroidA11yNode node;
  node.virtual_id = virtual_id;
  node.parent_virtual_id = parent_id;
  node.source_id = source.id;
  node.role = source.role;
  node.class_name = android_a11y_class_name(source.role);
  node.text = source.name;
  node.content_description = source.description;
  node.value = source.value;
  node.visible = source.visible;
  node.bounds = android_a11y_rect(source.bounds, density);
  node.focusable = source.focusable;
  node.interactive = source.interactive;
  node.checkable = is_checkable(source.role);
  node.editable = source.role == A11yRole::TextField;
  node.scrollable = is_scrollable(source.role);
  node.selected = source.role == A11yRole::Tab && source.focusable;
  node.actions = android_a11y_role_actions(source.role);
  if (!source.interactive) {
    node.actions &= ~static_cast<std::uint32_t>(AndroidA11yAction::click);
  }
  node.clickable = has_android_a11y_action(node.actions,
                                           AndroidA11yAction::click);
  if (source.focusable) {
    node.actions |= AndroidA11yAction::focus |
                    AndroidA11yAction::clear_focus;
  }
  node.children.reserve(source.children.size());
  out.nodes.push_back(std::move(node));

  for (const A11yNode& child : source.children) {
    const std::int32_t child_id = append_node(child, virtual_id, density, out);
    out.nodes[static_cast<std::size_t>(virtual_id)].children.push_back(child_id);
  }
  return virtual_id;
}

}  // namespace android_a11y_detail

inline AndroidA11yRect android_a11y_rect(LayoutRect bounds, double density) {
  if (!std::isfinite(bounds.x) || !std::isfinite(bounds.y) ||
      !std::isfinite(bounds.w) || !std::isfinite(bounds.h) ||
      !std::isfinite(density) || density <= 0.0) {
    return {};
  }
  AndroidA11yRect out;
  out.left = android_a11y_detail::to_pixel(bounds.x * density);
  out.top = android_a11y_detail::to_pixel(bounds.y * density);
  out.right = std::max(
      out.left,
      android_a11y_detail::to_pixel((bounds.x + bounds.w) * density));
  out.bottom = std::max(
      out.top,
      android_a11y_detail::to_pixel((bounds.y + bounds.h) * density));
  return out;
}

inline const AndroidA11yNode* AndroidA11yTree::find(
    std::int32_t virtual_id) const {
  if (virtual_id < 0 ||
      static_cast<std::size_t>(virtual_id) >= nodes.size()) {
    return nullptr;
  }
  const AndroidA11yNode& node = nodes[static_cast<std::size_t>(virtual_id)];
  return node.virtual_id == virtual_id ? &node : nullptr;
}

inline AndroidA11yTree build_android_a11y_tree(const A11yTree& tree,
                                               double density) {
  AndroidA11yTree out;
  if (tree.error.has_value()) {
    out.error = tree.error;
    return out;
  }
  if (tree.root.has_value()) {
    android_a11y_detail::append_node(*tree.root, -1, density, out);
  }
  return out;
}

inline AndroidA11yTree build_android_a11y_tree(const Node& root,
                                               LayoutRect viewport,
                                               double density) {
  return build_android_a11y_tree(build_a11y_tree(root, viewport), density);
}

}  // namespace poko::studio
