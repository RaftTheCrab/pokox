#include "poko/studio/ui_uia.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace poko::studio {
namespace {

[[nodiscard]] std::int32_t to_pixels(double value) {
  if (std::isnan(value)) return 0;
  if (value <= static_cast<double>(std::numeric_limits<std::int32_t>::min())) {
    return std::numeric_limits<std::int32_t>::min();
  }
  if (value >= static_cast<double>(std::numeric_limits<std::int32_t>::max())) {
    return std::numeric_limits<std::int32_t>::max();
  }
  return static_cast<std::int32_t>(std::lround(value));
}

[[nodiscard]] UiaElement to_uia(const A11yNode& node) {
  UiaElement out;
  out.id = node.id;
  out.role = node.role;
  out.control_type = uia_control_type_id(node.role);
  out.patterns = uia_patterns(node.role);
  out.name = node.name;
  out.help_text = node.description;
  out.value = node.value;
  out.visible = node.visible;
  out.bounds = uia_rect(node.bounds);
  out.focusable = node.focusable;
  out.interactive = node.interactive;
  out.children.reserve(node.children.size());
  for (const A11yNode& child : node.children) out.children.push_back(to_uia(child));
  return out;
}

}  // namespace

const char* uia_pattern_name(std::uint32_t mask) {
  switch (static_cast<UiaPattern>(mask)) {
    case UiaPattern::none:
      return "None";
    case UiaPattern::invoke:
      return "Invoke";
    case UiaPattern::toggle:
      return "Toggle";
    case UiaPattern::selection_item:
      return "SelectionItem";
    case UiaPattern::expand_collapse:
      return "ExpandCollapse";
    case UiaPattern::value:
      return "Value";
    case UiaPattern::range_value:
      return "RangeValue";
    case UiaPattern::scroll:
      return "Scroll";
    case UiaPattern::selection:
      return "Selection";
    case UiaPattern::window:
      return "Window";
    case UiaPattern::text:
      return "Text";
  }
  return "";
}

UiaRect uia_rect(LayoutRect bounds) {
  if (!std::isfinite(bounds.x) || !std::isfinite(bounds.y) || !std::isfinite(bounds.w) ||
      !std::isfinite(bounds.h)) {
    return {};
  }
  UiaRect out;
  out.left = to_pixels(bounds.x);
  out.top = to_pixels(bounds.y);
  out.right = std::max(out.left, to_pixels(bounds.x + bounds.w));
  out.bottom = std::max(out.top, to_pixels(bounds.y + bounds.h));
  return out;
}

UiaTree build_uia_tree(const A11yTree& tree) {
  UiaTree out;
  if (tree.error.has_value()) {
    out.error = tree.error;
    return out;
  }
  if (tree.root.has_value()) out.root = to_uia(*tree.root);
  return out;
}

UiaTree build_uia_tree(const Node& root, LayoutRect viewport) {
  return build_uia_tree(build_a11y_tree(root, viewport));
}

}  // namespace poko::studio
