// LOC-07: keyboard and gamepad navigation. Asserts that a five-control cross
// document with a nested panel yields the exact focusable pre-order, that next
// and previous wrap and a full traversal is a pure walk, that all four
// directions pick real neighbours, that the edge and geometric ties stay
// deterministic, that coincident centres fall back to the boundary, that
// duplicate ids still report a focus change by entry, that NaN bounds are
// skipped, that held pad input is edge-triggered, and that an empty tree has
// no focus.
#include "poko/studio/ui_focus.hpp"

#include <cstddef>
#include <cstdio>
#include <limits>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                                \
  do {                                                             \
    if (!(cond)) {                                                 \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                  \
    }                                                              \
  } while (0)

using namespace poko::studio;

Node make_node(std::string id, NodeType type = NodeType::Panel) {
  Node node;
  node.id = std::move(id);
  node.type = type;
  return node;
}

Size fixed(int px) {
  Size size;
  size.kind = SizeKind::Fixed;
  size.px = px;
  return size;
}

Node control(std::string id, Anchor anchor) {
  Node node = make_node(std::move(id), NodeType::BevelButton);
  node.text = node.id;
  node.layout.anchor = anchor;
  node.layout.width = fixed(64);
  node.layout.height = fixed(64);
  return node;
}

A11yTree cross_tree() {
  Node root = make_node("root");
  Node arms = make_node("arms");
  arms.layout.anchor = Anchor::Stretch;
  arms.children = {control("top", Anchor::Top), control("left", Anchor::Left)};

  Node caption = make_node("caption", NodeType::Label);
  caption.text = "Caption";

  root.children = {std::move(arms), control("center", Anchor::Center),
                   control("right", Anchor::Right), control("bottom", Anchor::Bottom),
                   std::move(caption)};
  return build_a11y_tree(root, LayoutRect{0.0, 0.0, 400.0, 400.0});
}

A11yTree tie_tree() {
  Node root = make_node("root");
  Node upper = control("upper", Anchor::TopLeft);
  upper.layout.offset.x = fixed(264);
  upper.layout.offset.y = fixed(104);
  Node lower = control("lower", Anchor::TopLeft);
  lower.layout.offset.x = fixed(264);
  lower.layout.offset.y = fixed(232);
  root.children = {control("hub", Anchor::Center), std::move(upper), std::move(lower)};
  return build_a11y_tree(root, LayoutRect{0.0, 0.0, 400.0, 400.0});
}

A11yTree coincident_tree() {
  Node root = make_node("root");
  root.children = {control("first", Anchor::TopLeft), control("second", Anchor::TopLeft)};
  return build_a11y_tree(root, LayoutRect{0.0, 0.0, 400.0, 400.0});
}

A11yTree duplicate_tree() {
  A11yNode first;
  first.id = "same";
  first.focusable = true;
  first.bounds = LayoutRect{0.0, 100.0, 40.0, 40.0};

  A11yNode second;
  second.id = "same";
  second.focusable = true;
  second.bounds = LayoutRect{100.0, 100.0, 40.0, 40.0};

  A11yTree tree;
  tree.root = A11yNode{};
  tree.root->children = {std::move(first), std::move(second)};
  return tree;
}

A11yTree nan_tree() {
  A11yNode real;
  real.id = "real";
  real.focusable = true;
  real.bounds = LayoutRect{0.0, 100.0, 40.0, 40.0};

  A11yNode bad;
  bad.id = "nan";
  bad.focusable = true;
  bad.bounds =
      LayoutRect{std::numeric_limits<double>::quiet_NaN(),
                 std::numeric_limits<double>::quiet_NaN(), 40.0, 40.0};

  A11yNode other;
  other.id = "other";
  other.focusable = true;
  other.bounds = LayoutRect{100.0, 100.0, 40.0, 40.0};

  A11yTree tree;
  tree.root = A11yNode{};
  tree.root->children = {std::move(real), std::move(bad), std::move(other)};
  return tree;
}

void collect_focusable(const A11yNode& node, std::vector<std::string>& out) {
  if (node.focusable) out.push_back(node.id);
  for (const A11yNode& child : node.children) collect_focusable(child, out);
}

void test_traversal() {
  const A11yTree tree = cross_tree();
  CHECK(tree.ok());
  if (!tree.ok() || !tree.root.has_value()) return;

  std::vector<std::string> expected;
  collect_focusable(*tree.root, expected);
  const std::vector<std::string> cross_order{"top", "left", "center", "right", "bottom"};
  CHECK(expected == cross_order);
  CHECK(expected.size() == 5);

  FocusRing ring(tree);
  CHECK(ring.size() == expected.size());
  CHECK(ring.size() == interactive_count(tree));
  CHECK(!ring.empty());
  CHECK(ring.focused_id() == std::string_view{expected.front()});

  std::vector<std::string> visited;
  std::string_view current = ring.focused_id();
  for (std::size_t i = 0; i < expected.size(); ++i) {
    visited.push_back(std::string{current});
    current = ring.focus_next();
  }
  CHECK(visited == expected);
  CHECK(current == std::string_view{expected.front()});
  CHECK(ring.focused_id() == std::string_view{expected.front()});
  CHECK(ring.full_traversal());

  CHECK(ring.set_focus(expected.front()));
  CHECK(ring.focus_prev() == std::string_view{expected.back()});
  CHECK(ring.focus_next() == std::string_view{expected.front()});

  CHECK(ring.set_focus(expected[2]));
  CHECK(ring.full_traversal());
  CHECK(ring.focused_id() == std::string_view{expected[2]});
}

void test_move() {
  const A11yTree tree = cross_tree();
  FocusRing ring(tree);

  CHECK(ring.set_focus("center"));
  CHECK(ring.move(FocusDirection::Right) == std::string_view{"right"});
  CHECK(ring.set_focus("center"));
  CHECK(ring.move(FocusDirection::Down) == std::string_view{"bottom"});
  CHECK(ring.set_focus("center"));
  CHECK(ring.move(FocusDirection::Left) == std::string_view{"left"});
  CHECK(ring.set_focus("center"));
  CHECK(ring.move(FocusDirection::Up) == std::string_view{"top"});

  CHECK(ring.set_focus("top"));
  CHECK(ring.move(FocusDirection::Up) == std::string_view{"top"});
  CHECK(ring.focused_id() == std::string_view{"top"});
}

void test_tie() {
  const A11yTree tree = tie_tree();
  CHECK(tree.ok());
  FocusRing ring(tree);
  CHECK(ring.size() == 3);
  CHECK(ring.focused_id() == std::string_view{"hub"});
  CHECK(ring.move(FocusDirection::Right) == std::string_view{"upper"});
}

void test_score_beats_primary_distance() {
  A11yNode hub;
  hub.id = "hub";
  hub.focusable = true;
  hub.bounds = LayoutRect{200.0, 200.0, 40.0, 40.0};

  A11yNode straight;
  straight.id = "straight";
  straight.focusable = true;
  straight.bounds = LayoutRect{270.0, 200.0, 40.0, 40.0};

  A11yNode angled;
  angled.id = "angled";
  angled.focusable = true;
  angled.bounds = LayoutRect{230.0, 240.0, 40.0, 40.0};

  A11yTree tree;
  tree.root = A11yNode{};
  tree.root->children = {std::move(straight), std::move(angled), std::move(hub)};

  FocusRing ring(tree);
  CHECK(ring.set_focus("hub"));
  CHECK(ring.move(FocusDirection::Right) == std::string_view{"straight"});
}

void test_equal_scores_keep_preorder() {
  A11yNode hub;
  hub.id = "hub";
  hub.focusable = true;
  hub.bounds = LayoutRect{200.0, 200.0, 40.0, 40.0};

  A11yNode first;
  first.id = "first";
  first.focusable = true;
  first.bounds = LayoutRect{260.0, 200.0, 40.0, 40.0};

  A11yNode second;
  second.id = "second";
  second.focusable = true;
  second.bounds = LayoutRect{240.0, 210.0, 40.0, 40.0};

  A11yTree tree;
  tree.root = A11yNode{};
  tree.root->children = {std::move(hub), std::move(first), std::move(second)};

  FocusRing ring(tree);
  CHECK(ring.set_focus("hub"));
  CHECK(ring.move(FocusDirection::Right) == std::string_view{"first"});
}

void test_coincident() {
  const A11yTree tree = coincident_tree();
  CHECK(tree.ok());
  FocusRing ring(tree);
  CHECK(ring.size() == 2);
  CHECK(ring.focused_id() == std::string_view{"first"});
  CHECK(ring.move(FocusDirection::Right) == std::string_view{"second"});
  CHECK(ring.move(FocusDirection::Down) == std::string_view{"first"});
}

void test_duplicate_ids() {
  const A11yTree tree = duplicate_tree();
  FocusRing ring(tree);
  CHECK(ring.size() == 2);

  PadState right;
  right.right = true;
  const PadEvent event = ring.step(right);
  CHECK(event.changed);
  CHECK(event.focused_id == "same");
  CHECK(ring.focused_id() == std::string_view{"same"});
  CHECK(!ring.full_traversal());
}

void test_nan_bounds() {
  const A11yTree tree = nan_tree();
  FocusRing ring(tree);
  CHECK(ring.size() == 3);
  CHECK(ring.focused_id() == std::string_view{"real"});
  CHECK(ring.move(FocusDirection::Right) == std::string_view{"other"});
}

void test_set_focus() {
  const A11yTree tree = cross_tree();
  FocusRing ring(tree);

  CHECK(ring.set_focus("top"));
  CHECK(!ring.set_focus("caption"));
  CHECK(ring.focused_id() == std::string_view{"top"});
  CHECK(!ring.set_focus("missing"));
  CHECK(ring.focused_id() == std::string_view{"top"});
}

void test_pad() {
  const A11yTree tree = cross_tree();
  FocusRing ring(tree);
  CHECK(ring.focused_id() == std::string_view{"top"});

  PadState down;
  down.down = true;
  PadEvent event = ring.step(down);
  CHECK(event.changed);
  CHECK(event.focused_id == "center");
  CHECK(event.activated_id.empty());
  CHECK(ring.focused_id() == std::string_view{"center"});

  event = ring.step(down);
  CHECK(!event.changed);
  CHECK(event.focused_id == "center");

  event = ring.step(PadState{});
  CHECK(!event.changed);

  event = ring.step(down);
  CHECK(event.changed);
  CHECK(event.focused_id == "bottom");

  PadState confirm;
  confirm.confirm = true;
  event = ring.step(confirm);
  CHECK(event.activated_id == "bottom");
  CHECK(!event.changed);

  event = ring.step(confirm);
  CHECK(event.activated_id.empty());

  event = ring.step(PadState{});
  event = ring.step(confirm);
  CHECK(event.activated_id == "bottom");
}

void test_empty() {
  FocusRing ring{A11yTree{}};
  CHECK(ring.size() == 0);
  CHECK(ring.empty());
  CHECK(ring.focused_id().empty());
  CHECK(ring.focus_next().empty());
  CHECK(ring.focus_prev().empty());
  CHECK(ring.move(FocusDirection::Left).empty());
  CHECK(!ring.set_focus("anything"));
  CHECK(ring.full_traversal());

  PadState right;
  right.right = true;
  const PadEvent event = ring.step(right);
  CHECK(event.focused_id.empty());
  CHECK(event.activated_id.empty());
  CHECK(!event.changed);

  PadState confirm;
  confirm.confirm = true;
  CHECK(ring.step(confirm).activated_id.empty());
}

}  // namespace

int main() {
  test_traversal();
  test_move();
  test_tie();
  test_score_beats_primary_distance();
  test_equal_scores_keep_preorder();
  test_coincident();
  test_duplicate_ids();
  test_nan_bounds();
  test_set_focus();
  test_pad();
  test_empty();
  if (failures != 0) {
    std::fprintf(stderr, "ui_focus_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_focus_test: all checks passed\n");
  return 0;
}
