// STU-02: the constraint layout solver. Asserts the resolution-independent
// box model (anchors, fixed/percent/fill, insets, clamps) and the constraint
// relations, including their error locations.
#include "poko/studio/ui_layout.hpp"

#include <cstdio>
#include <string>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

using poko::studio::Anchor;
using poko::studio::LayoutErrorCode;
using poko::studio::LayoutRect;
using poko::studio::LayoutResult;
using poko::studio::Node;
using poko::studio::NodeType;
using poko::studio::Size;
using poko::studio::SizeKind;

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

Size percent(int value) {
  Size size;
  size.kind = SizeKind::Percent;
  size.percent = value;
  return size;
}

Size fill() {
  Size size;
  size.kind = SizeKind::Fill;
  return size;
}

bool rect_is(const LayoutRect& rect, double x, double y, double w, double h) {
  return rect.x == x && rect.y == y && rect.w == w && rect.h == h;
}

bool rect_is_scaled(const LayoutRect& a, const LayoutRect& b, double factor) {
  return b.x == a.x * factor && b.y == a.y * factor && b.w == a.w * factor &&
         b.h == a.h * factor;
}

bool rect_eq(const LayoutRect& a, const LayoutRect& b) {
  return a.x == b.x && a.y == b.y && a.w == b.w && a.h == b.h;
}

LayoutResult empty_solve(const LayoutRect& viewport) {
  return poko::studio::solve_layout(make_node("root"), viewport);
}

void root_fills_viewport_and_ignores_its_layout() {
  Node root = make_node("root");
  root.layout.anchor = Anchor::Center;
  root.layout.width = fixed(50);
  root.layout.height = fixed(50);
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 800.0, 600.0});
  CHECK(result.ok());
  const LayoutRect* rect = result.bounds_of("root");
  CHECK(rect && rect_is(*rect, 0.0, 0.0, 800.0, 600.0));
}

void center_anchor_and_percent_height() {
  Node root = make_node("root");
  Node panel = make_node("panel");
  panel.layout.anchor = Anchor::Center;
  panel.layout.width = fixed(480);
  panel.layout.height = percent(50);
  root.children.push_back(panel);
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 1280.0, 720.0});
  CHECK(result.ok());
  const LayoutRect* rect = result.bounds_of("panel");
  CHECK(rect && rect_is(*rect, 400.0, 180.0, 480.0, 360.0));
  CHECK(result.bounds_of("missing") == nullptr);
}

void all_anchors_place_fixed_boxes() {
  const Anchor anchors[] = {Anchor::TopLeft,  Anchor::Top,       Anchor::TopRight,
                            Anchor::Left,     Anchor::Center,    Anchor::Right,
                            Anchor::BottomLeft, Anchor::Bottom,  Anchor::BottomRight};
  const double expected[][2] = {{10.0, 20.0},  {460.0, 20.0}, {890.0, 20.0},
                                {10.0, 295.0}, {460.0, 295.0}, {890.0, 295.0},
                                {10.0, 530.0}, {460.0, 530.0}, {890.0, 530.0}};
  Node root = make_node("root");
  for (int i = 0; i < 9; ++i) {
    Node node = make_node("a" + std::to_string(i));
    node.layout.anchor = anchors[i];
    node.layout.width = fixed(100);
    node.layout.height = fixed(50);
    node.layout.offset.x = fixed(10);
    node.layout.offset.y = fixed(20);
    root.children.push_back(node);
  }
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 1000.0, 600.0});
  CHECK(result.ok());
  for (int i = 0; i < 9; ++i) {
    const LayoutRect* rect = result.bounds_of("a" + std::to_string(i));
    CHECK(rect && rect_is(*rect, expected[i][0], expected[i][1], 100.0, 50.0));
  }
}

void stretch_pins_all_edges() {
  Node root = make_node("root");
  Node child = make_node("stretch");
  child.layout.anchor = Anchor::Stretch;
  root.children.push_back(child);
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 320.0, 200.0});
  CHECK(result.ok());
  const LayoutRect* rect = result.bounds_of("stretch");
  CHECK(rect && rect_is(*rect, 0.0, 0.0, 320.0, 200.0));
}

void padding_and_margin_inset_the_box() {
  Node root = make_node("root");
  root.style.padding = {10, 10, 10, 10};
  Node filling = make_node("filling");
  filling.layout.width = fill();
  filling.layout.height = fill();
  filling.style.margin = {5, 5, 5, 5};
  Node corner = make_node("corner");
  corner.layout.anchor = Anchor::BottomRight;
  corner.layout.width = fixed(50);
  corner.layout.height = fixed(50);
  corner.style.margin = {5, 5, 5, 5};
  root.children.push_back(filling);
  root.children.push_back(corner);
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 400.0, 300.0});
  CHECK(result.ok());
  const LayoutRect* filled = result.bounds_of("filling");
  CHECK(filled && rect_is(*filled, 15.0, 15.0, 370.0, 270.0));
  const LayoutRect* bottom_right = result.bounds_of("corner");
  CHECK(bottom_right && rect_is(*bottom_right, 335.0, 235.0, 50.0, 50.0));
}

void min_and_max_clamp() {
  Node root = make_node("root");
  Node fill_capped = make_node("fill_capped");
  fill_capped.layout.width = fill();
  fill_capped.layout.height = fill();
  fill_capped.layout.max_width = fixed(200);
  Node fixed_floored = make_node("fixed_floored");
  fixed_floored.layout.width = fixed(400);
  fixed_floored.layout.height = fixed(100);
  fixed_floored.layout.min_width = fixed(480);
  Node percent_floored = make_node("percent_floored");
  percent_floored.layout.width = percent(10);
  percent_floored.layout.height = fixed(10);
  percent_floored.layout.min_width = percent(25);
  Node min_beats_max = make_node("min_beats_max");
  min_beats_max.layout.width = fixed(300);
  min_beats_max.layout.height = fixed(10);
  min_beats_max.layout.min_width = fixed(480);
  min_beats_max.layout.max_width = fixed(400);
  root.children = {fill_capped, fixed_floored, percent_floored, min_beats_max};
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 1000.0, 600.0});
  CHECK(result.ok());
  CHECK(result.bounds_of("fill_capped")->w == 200.0);
  CHECK(result.bounds_of("fixed_floored")->w == 480.0);
  CHECK(result.bounds_of("percent_floored")->w == 250.0);
  CHECK(result.bounds_of("min_beats_max")->w == 480.0);
}

void same_document_scales_exactly_at_higher_resolution() {
  Node root = make_node("root");
  Node relative = make_node("relative");
  relative.layout.width = percent(25);
  relative.layout.height = percent(50);
  Node filling = make_node("filling");
  filling.layout.width = fill();
  filling.layout.height = fill();
  Node fixed_node = make_node("fixed");
  fixed_node.layout.width = fixed(64);
  fixed_node.layout.height = fixed(64);
  root.children = {relative, filling, fixed_node};

  const LayoutResult small =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 640.0, 360.0});
  const LayoutResult large =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 1280.0, 720.0});
  const LayoutResult huge =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 2560.0, 1440.0});
  CHECK(small.ok() && large.ok() && huge.ok());
  if (!small.ok() || !large.ok() || !huge.ok()) return;

  for (const char* id : {"relative", "filling"}) {
    CHECK(rect_is_scaled(*small.bounds_of(id), *large.bounds_of(id), 2.0));
    CHECK(rect_is_scaled(*small.bounds_of(id), *huge.bounds_of(id), 4.0));
  }
  CHECK(rect_eq(*small.bounds_of("fixed"), *large.bounds_of("fixed")));
  CHECK(rect_eq(*small.bounds_of("fixed"), *huge.bounds_of("fixed")));
  CHECK(small.bounds_of("fixed")->w == 64.0);
}

void constraints_move_and_resize_siblings() {
  Node root = make_node("root");
  Node a = make_node("a");
  a.layout.width = fixed(100);
  a.layout.height = fixed(100);
  Node b = make_node("b");
  b.layout.width = fixed(50);
  b.layout.height = fixed(50);
  b.layout.offset.x = fixed(300);
  b.layout.constraints = {"b.right == a.right"};
  root.children = {a, b};

  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 800.0, 600.0});
  CHECK(result.ok());
  const LayoutRect* rect = result.bounds_of("b");
  CHECK(rect && rect_is(*rect, 50.0, 0.0, 50.0, 50.0));

  Node root2 = make_node("root");
  Node a2 = make_node("a");
  a2.layout.width = fixed(100);
  a2.layout.height = fixed(100);
  Node b2 = make_node("b");
  b2.layout.width = fixed(50);
  b2.layout.height = fixed(50);
  b2.layout.offset.x = fixed(300);
  b2.layout.constraints = {"b.left == a.right + 8"};
  root2.children = {a2, b2};
  const LayoutResult offset_result =
      poko::studio::solve_layout(root2, LayoutRect{0.0, 0.0, 800.0, 600.0});
  CHECK(offset_result.ok());
  CHECK(offset_result.bounds_of("b")->x == 108.0);

  Node root3 = make_node("root");
  Node a3 = make_node("a");
  a3.layout.width = fixed(100);
  a3.layout.height = fixed(100);
  Node b3 = make_node("b");
  b3.layout.width = fixed(50);
  b3.layout.height = fixed(50);
  b3.layout.constraints = {"b.width == a.width + 20"};
  root3.children = {a3, b3};
  const LayoutResult width_result =
      poko::studio::solve_layout(root3, LayoutRect{0.0, 0.0, 800.0, 600.0});
  CHECK(width_result.ok());
  CHECK(width_result.bounds_of("b")->w == 120.0);
}

void constrained_panel_re_solves_its_subtree() {
  Node root = make_node("root");
  Node marker = make_node("marker");
  marker.layout.width = fixed(100);
  marker.layout.height = fixed(100);
  Node panel = make_node("panel");
  panel.layout.width = fixed(100);
  panel.layout.height = fixed(100);
  panel.layout.constraints = {"panel.top == marker.bottom"};
  Node inner = make_node("inner");
  inner.layout.width = fill();
  inner.layout.height = fill();
  panel.children.push_back(inner);
  root.children = {marker, panel};

  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 800.0, 600.0});
  CHECK(result.ok());
  CHECK(result.bounds_of("panel")->y == 100.0);
  const LayoutRect* inner_rect = result.bounds_of("inner");
  CHECK(inner_rect && rect_is(*inner_rect, 0.0, 100.0, 100.0, 100.0));
}

LayoutResult solve_pair(const std::string& a_constraint,
                        const std::string& b_constraint) {
  Node root = make_node("root");
  Node a = make_node("a");
  Node b = make_node("b");
  if (!a_constraint.empty()) a.layout.constraints = {a_constraint};
  if (!b_constraint.empty()) b.layout.constraints = {b_constraint};
  root.children = {a, b};
  return poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 640.0, 480.0});
}

void constraint_errors_have_locations() {
  LayoutResult malformed = solve_pair("a.right = b.left", "");
  CHECK(malformed.error &&
        malformed.error->code == LayoutErrorCode::malformed_constraint);
  CHECK(malformed.error && malformed.error->path == "a.layout.constraints[0]");

  malformed = solve_pair("a.middle == b.left", "");
  CHECK(malformed.error &&
        malformed.error->code == LayoutErrorCode::malformed_constraint);

  malformed = solve_pair("a.left == ghost.left", "");
  CHECK(malformed.error && malformed.error->code == LayoutErrorCode::unknown_node);

  const LayoutResult circular =
      solve_pair("a.left == b.left", "b.left == a.left");
  CHECK(circular.error &&
        circular.error->code == LayoutErrorCode::circular_constraint);
}

void duplicate_ids_are_rejected() {
  Node root = make_node("root");
  root.children = {make_node("dup"), make_node("dup")};
  const LayoutResult result =
      poko::studio::solve_layout(root, LayoutRect{0.0, 0.0, 100.0, 100.0});
  CHECK(result.error && result.error->code == LayoutErrorCode::duplicate_id);
}

void document_limits_are_enforced() {
  Node deep = make_node("root");
  Node* cursor = &deep;
  for (int i = 0; i < 33; ++i) {
    cursor->children.push_back(make_node("deep" + std::to_string(i)));
    cursor = &cursor->children.back();
  }
  const LayoutResult too_deep =
      poko::studio::solve_layout(deep, LayoutRect{0.0, 0.0, 100.0, 100.0});
  CHECK(too_deep.error && too_deep.error->code == LayoutErrorCode::depth_limit);

  Node wide = make_node("root");
  for (int i = 0; i < 5000; ++i)
    wide.children.push_back(make_node("wide" + std::to_string(i)));
  const LayoutResult too_wide =
      poko::studio::solve_layout(wide, LayoutRect{0.0, 0.0, 100.0, 100.0});
  CHECK(too_wide.error && too_wide.error->code == LayoutErrorCode::node_limit);
}

}  // namespace

int main() {
  root_fills_viewport_and_ignores_its_layout();
  center_anchor_and_percent_height();
  all_anchors_place_fixed_boxes();
  stretch_pins_all_edges();
  padding_and_margin_inset_the_box();
  min_and_max_clamp();
  same_document_scales_exactly_at_higher_resolution();
  constraints_move_and_resize_siblings();
  constrained_panel_re_solves_its_subtree();
  constraint_errors_have_locations();
  duplicate_ids_are_rejected();
  document_limits_are_enforced();
  if (failures != 0) {
    std::fprintf(stderr, "%d ui_layout check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_layout_test: all checks passed\n");
  return 0;
}
