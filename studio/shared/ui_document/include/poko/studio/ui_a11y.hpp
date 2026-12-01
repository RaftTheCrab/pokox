#pragma once

#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace poko::studio {

// LOC-06: the accessibility tree. The layout solver places every document node;
// this pass turns those boxes into the semantic tree the Windows UIA and Android
// AccessibilityNodeInfo adapters consume, so neither platform bridge reads
// `.ui.json` itself. Every node gets a role from its type, an accessible name
// (the node text, else its `bind` label, else the role name for an icon-only
// control), the solver's bounds and the interaction flags adapters need; nodes
// are emitted in document pre-order. Names that start with `@` are catalog keys
// the shell resolves. Unnamed structural panels with no interactive descendant
// and no visibility binding are collapsed into their parent group, and the root
// is always kept.

enum class A11yRole : std::uint8_t {
  Group,
  Text,
  Button,
  Checkbox,
  Radio,
  ComboBox,
  Slider,
  ProgressBar,
  ScrollBar,
  List,
  ListItem,
  Grid,
  TabList,
  Tab,
  Tooltip,
  Dialog,
  Window,
  TitleBar,
  TextField,
  MenuBar,
  Menu,
  Pane,
  Image,
  RichText,
};

struct A11yNode {
  std::string id;
  A11yRole role = A11yRole::Group;
  std::string name;
  std::string description;
  LayoutRect bounds{};
  bool focusable = false;
  bool interactive = false;
  // The node's writable state binding (`bindTwoWay`) when it has one; resolving
  // it against live @state is the shell's job.
  std::string value;
  // The `visible` expression when the node is state-gated; adapters hide a node
  // whose expression the shell evaluates false.
  std::string visible;
  std::vector<A11yNode> children;

  [[nodiscard]] bool operator==(const A11yNode&) const = default;
};

struct A11yTree {
  std::optional<A11yNode> root;
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
};

// Solves the document at `viewport` exactly as render_preview does and maps
// every node to its accessibility role. A tree that reports an error carries no
// root.
[[nodiscard]] A11yTree build_a11y_tree(const Node& root, LayoutRect viewport);

// Stable names adapters can switch on: "Button", "Checkbox", ... The empty
// string is returned for a value outside the enum.
[[nodiscard]] const char* a11y_role_name(A11yRole role);

// Number of nodes flagged `interactive` in the tree; zero when there is no root.
[[nodiscard]] std::size_t interactive_count(const A11yTree& tree);

}  // namespace poko::studio
