#pragma once

#include "poko/studio/ui_document.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-02: the constraint layout solver. It turns the STU-01 typed node tree
// into absolute boxes for one viewport. The solver is deterministic and
// resolution-independent: fixed sizes stay fixed, percent and fill sizes are
// recomputed from the parent content box, so the same document solved at 2x
// resolution yields exactly 2x boxes for every resolution-relative node.
//
// Box model: a child is placed inside its parent's content box (the parent
// rect inset by the parent's padding), and its own margin insets the space it
// can use. `offset` shifts the anchored position; for Left/Top anchors a
// positive offset moves right/down, for Right/Bottom anchors it moves inward.
// `Stretch` pins all four edges and ignores width/height. min/max clauses win
// over fill.

struct LayoutRect {
  double x = 0.0;
  double y = 0.0;
  double w = 0.0;
  double h = 0.0;

  [[nodiscard]] bool operator==(const LayoutRect&) const = default;
};

enum class LayoutErrorCode : std::uint8_t {
  ok = 0,
  duplicate_id,          // two nodes share one id in a programmatic tree
  unknown_node,          // a constraint names a node that does not exist
  malformed_constraint,  // syntax or an unsupported edge/operator
  circular_constraint,   // relations that depend on each other
  depth_limit,           // nesting exceeds the document depth limit
  node_limit,            // the tree exceeds the document node limit
};

struct LayoutError {
  LayoutErrorCode code = LayoutErrorCode::malformed_constraint;
  std::string path;  // owning node id, e.g. "buyBtn.layout.constraints[0]"
  std::string detail;
};

struct LayoutEntry {
  const Node* node = nullptr;
  LayoutRect bounds{};
};

struct LayoutResult {
  std::vector<LayoutEntry> nodes;  // pre-order, root first
  std::optional<LayoutError> error;

  [[nodiscard]] bool ok() const { return !error.has_value(); }
  [[nodiscard]] const LayoutRect* bounds_of(std::string_view id) const;
};

// The root fills `viewport`; its own anchor and size are ignored. Constraint
// relations are absolute-edge equalities between already placed nodes:
// `<id>.<edge> == <id>.<edge> [+|- <integer>]`, where edge is one of
// left/right/top/bottom/width/height. The relation adjusts the left-hand box
// (moving an edge, or resizing for width/height) and re-solves its subtree.
//
// Two containers place their children themselves and ignore the child anchor:
// an `InventoryGrid` fills `columns` lanes left to right with square cells that
// fit both its box and its row count, and a `TabStrip` splits its width evenly
// across its children. Both keep every child inside the container's content box.
[[nodiscard]] LayoutResult solve_layout(const Node& root, LayoutRect viewport);

}  // namespace poko::studio
