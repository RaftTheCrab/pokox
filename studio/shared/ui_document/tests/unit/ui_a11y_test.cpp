// LOC-06: accessibility tree generation. Asserts the role mapping for every
// node type, that one document holding every interactive type yields exactly
// the interactive set, accessible names from text or a bind label, bounds equal
// to the layout solver's, the collapse rule for unnamed panels, pre-order on a
// deep tree, and the error/no-root contract for a broken layout.
#include "poko/studio/ui_a11y.hpp"
#include "poko/studio/ui_layout.hpp"

#include <cstdio>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

int failures = 0;

#define CHECK(cond)                                               \
  do {                                                            \
    if (!(cond)) {                                                \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                                 \
    }                                                             \
  } while (0)

using poko::studio::A11yNode;
using poko::studio::A11yRole;
using poko::studio::A11yTree;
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

const A11yNode* find_a11y(const A11yNode& node, std::string_view id) {
  if (node.id == id) return &node;
  for (const A11yNode& child : node.children) {
    if (const A11yNode* found = find_a11y(child, id); found != nullptr) return found;
  }
  return nullptr;
}

const A11yNode* find_in_tree(const A11yTree& tree, std::string_view id) {
  return tree.root.has_value() ? find_a11y(*tree.root, id) : nullptr;
}

std::optional<A11yRole> role_of(const A11yTree& tree, std::string_view id) {
  const A11yNode* node = find_in_tree(tree, id);
  return node != nullptr ? std::optional<A11yRole>(node->role) : std::nullopt;
}

void collect_ids(const A11yNode& node, std::vector<std::string>& out) {
  out.push_back(node.id);
  for (const A11yNode& child : node.children) collect_ids(child, out);
}

std::vector<std::string> a11y_ids(const A11yTree& tree) {
  std::vector<std::string> ids;
  if (tree.root.has_value()) collect_ids(*tree.root, ids);
  return ids;
}

bool rect_is(const LayoutRect& rect, const LayoutRect& expected) {
  return rect.x == expected.x && rect.y == expected.y && rect.w == expected.w &&
         rect.h == expected.h;
}

struct RoleCase {
  NodeType type;
  A11yRole role;
  const char* id;
  bool interactive;
};

constexpr RoleCase kRoleCases[] = {
    {NodeType::Panel, A11yRole::Group, "panel", false},
    {NodeType::Label, A11yRole::Text, "label", false},
    {NodeType::Image, A11yRole::Image, "image", false},
    {NodeType::BevelButton, A11yRole::Button, "bevel_button", true},
    {NodeType::GlossInput, A11yRole::TextField, "gloss_input", true},
    {NodeType::Checkbox, A11yRole::Checkbox, "checkbox", true},
    {NodeType::Radio, A11yRole::Radio, "radio", true},
    {NodeType::ComboBox, A11yRole::ComboBox, "combo_box", true},
    {NodeType::Slider, A11yRole::Slider, "slider", true},
    {NodeType::ProgressBar, A11yRole::ProgressBar, "progress_bar", false},
    {NodeType::Scrollbar, A11yRole::ScrollBar, "scrollbar", true},
    {NodeType::ListView, A11yRole::List, "list_view", true},
    {NodeType::InventoryGrid, A11yRole::Grid, "inventory_grid", true},
    {NodeType::TabStrip, A11yRole::TabList, "tab_strip", true},
    {NodeType::Tooltip, A11yRole::Tooltip, "tooltip", false},
    {NodeType::Dialog, A11yRole::Dialog, "dialog", false},
    {NodeType::WindowFrame, A11yRole::Window, "window_frame", false},
    {NodeType::TitleBar, A11yRole::TitleBar, "title_bar", false},
    {NodeType::RichText, A11yRole::RichText, "rich_text", false},
    {NodeType::TreeView, A11yRole::List, "tree_view", true},
    {NodeType::MenuBar, A11yRole::MenuBar, "menu_bar", true},
    {NodeType::SplitPane, A11yRole::Pane, "split_pane", true},
    {NodeType::Carousel, A11yRole::Group, "carousel", true},
    {NodeType::ColorPicker, A11yRole::Button, "color_picker", true},
    {NodeType::FilePicker, A11yRole::Button, "file_picker", true},
    {NodeType::Graph, A11yRole::Image, "graph", false},
    {NodeType::VideoSurface, A11yRole::Image, "video_surface", true},
    {NodeType::ToastArea, A11yRole::Group, "toast_area", false},
};

void every_node_type_maps_to_its_role() {
  Node root = make_node("root");
  root.text = "root";
  for (const RoleCase& item : kRoleCases) {
    Node child = make_node(item.id, item.type);
    child.text = item.id;
    root.children.push_back(std::move(child));
  }

  const A11yTree tree = build_a11y_tree(root, LayoutRect{0.0, 0.0, 640.0, 480.0});
  CHECK(tree.ok());
  CHECK(tree.root.has_value());
  if (!tree.root.has_value()) return;

  CHECK(tree.root->role == A11yRole::Group);
  CHECK(!tree.root->interactive);
  CHECK(!tree.root->focusable);
  CHECK(a11y_ids(tree).size() == std::size(kRoleCases) + 1);

  std::size_t expected_interactive = 0;
  std::size_t seen_interactive = 0;
  for (const RoleCase& item : kRoleCases) {
    if (item.interactive) ++expected_interactive;
    const A11yNode* node = find_in_tree(tree, item.id);
    CHECK(node != nullptr);
    if (node == nullptr) continue;
    CHECK(node->role == item.role);
    CHECK(node->interactive == item.interactive);
    CHECK(node->focusable == node->interactive);
    if (node->interactive) ++seen_interactive;
  }
  CHECK(expected_interactive == 17);
  CHECK(seen_interactive == expected_interactive);
  CHECK(interactive_count(tree) == expected_interactive);

  CHECK(role_of(tree, "bevel_button") == A11yRole::Button);
  CHECK(role_of(tree, "checkbox") == A11yRole::Checkbox);
  CHECK(role_of(tree, "slider") == A11yRole::Slider);

  const A11yNode* label = find_in_tree(tree, "label");
  CHECK(label != nullptr);
  CHECK(label != nullptr && label->role == A11yRole::Text);
  CHECK(label != nullptr && !label->interactive && !label->focusable);
}

void names_come_from_text_then_bind() {
  Node root = make_node("root");
  root.text = "Screen";

  Node buy = make_node("buy", NodeType::BevelButton);
  buy.text = "Buy";

  Node buy_now = make_node("buy_now", NodeType::BevelButton);
  buy_now.text = "Buy Now";
  buy_now.bind = "buy_label";

  Node muted = make_node("muted", NodeType::Checkbox);
  muted.bind = "muted";

  Node email = make_node("email", NodeType::GlossInput);
  email.text = "Email";
  email.bind_two_way = "email";

  root.children = {buy, buy_now, muted, email};
  const A11yTree tree = build_a11y_tree(root, LayoutRect{0.0, 0.0, 400.0, 300.0});
  CHECK(tree.ok());

  const A11yNode* buy_node = find_in_tree(tree, "buy");
  CHECK(buy_node != nullptr);
  CHECK(buy_node != nullptr && buy_node->name == "Buy");
  CHECK(buy_node != nullptr && buy_node->value.empty());

  const A11yNode* buy_now_node = find_in_tree(tree, "buy_now");
  CHECK(buy_now_node != nullptr);
  CHECK(buy_now_node != nullptr && buy_now_node->name == "Buy Now");

  const A11yNode* muted_node = find_in_tree(tree, "muted");
  CHECK(muted_node != nullptr);
  CHECK(muted_node != nullptr && muted_node->name == "muted");

  const A11yNode* email_node = find_in_tree(tree, "email");
  CHECK(email_node != nullptr);
  CHECK(email_node != nullptr && email_node->name == "Email");
  CHECK(email_node != nullptr && email_node->value == "email");
}

void bounds_match_the_layout_solver() {
  Node root = make_node("root");
  root.text = "Screen";

  Node header = make_node("header", NodeType::Label);
  header.text = "Title";
  header.layout.width = fixed(320);
  header.layout.height = fixed(48);

  Node column = make_node("column");
  column.text = "Column";
  column.layout.offset.x = fixed(16);
  column.layout.offset.y = fixed(64);
  column.layout.width = fixed(200);
  column.layout.height = fixed(120);

  Node go = make_node("go", NodeType::BevelButton);
  go.text = "Go";
  go.layout.anchor = Anchor::BottomRight;
  go.layout.width = fixed(80);
  go.layout.height = fixed(32);
  column.children.push_back(go);

  root.children = {header, column};

  const LayoutRect viewport{0.0, 0.0, 800.0, 600.0};
  const LayoutResult layout = solve_layout(root, viewport);
  CHECK(layout.ok());
  const A11yTree tree = build_a11y_tree(root, viewport);
  CHECK(tree.ok());
  CHECK(tree.root.has_value());
  CHECK(tree.root.has_value() && rect_is(tree.root->bounds, viewport));

  const char* ids[] = {"root", "header", "column", "go"};
  for (const char* id : ids) {
    const LayoutRect* expected = layout.bounds_of(id);
    const A11yNode* node = find_in_tree(tree, id);
    CHECK(expected != nullptr);
    CHECK(node != nullptr);
    if (expected != nullptr && node != nullptr) CHECK(rect_is(node->bounds, *expected));
  }
}

void unnamed_panels_collapse_without_losing_content() {
  Node root = make_node("root");

  Node wrap = make_node("wrap");
  Node note = make_node("note", NodeType::Label);
  note.text = "Note";
  wrap.children = {note};

  Node card = make_node("card");
  card.text = "Card";
  Node caption = make_node("caption", NodeType::Label);
  caption.text = "Caption";
  card.children = {caption};

  Node live = make_node("live");
  Node go = make_node("go", NodeType::BevelButton);
  go.text = "Go";
  live.children = {go};

  Node empty = make_node("empty");

  root.children = {wrap, card, live, empty};

  const A11yTree tree = build_a11y_tree(root, LayoutRect{0.0, 0.0, 480.0, 320.0});
  CHECK(tree.ok());
  const std::vector<std::string> expected{"root", "note", "card", "caption", "live", "go"};
  CHECK(a11y_ids(tree) == expected);
  CHECK(find_in_tree(tree, "wrap") == nullptr);
  CHECK(find_in_tree(tree, "empty") == nullptr);

  const A11yNode* live_node = find_in_tree(tree, "live");
  CHECK(live_node != nullptr);
  CHECK(live_node != nullptr && live_node->role == A11yRole::Group);
  CHECK(live_node != nullptr && !live_node->interactive && !live_node->focusable);
  CHECK(interactive_count(tree) == 1);
}

void deep_tree_keeps_document_preorder() {
  Node root = make_node("n0");
  root.text = "Level 0";
  Node* parent = &root;
  for (int i = 1; i <= 32; ++i) {
    Node child = make_node("n" + std::to_string(i));
    child.text = "Level " + std::to_string(i);
    parent->children.push_back(std::move(child));
    parent = &parent->children.back();
  }

  const A11yTree tree = build_a11y_tree(root, LayoutRect{0.0, 0.0, 320.0, 240.0});
  CHECK(tree.ok());
  std::vector<std::string> expected;
  for (int i = 0; i <= 32; ++i) expected.push_back("n" + std::to_string(i));
  CHECK(a11y_ids(tree) == expected);

  Node too_root = make_node("n0");
  too_root.text = "Level 0";
  parent = &too_root;
  for (int i = 1; i <= 33; ++i) {
    Node child = make_node("n" + std::to_string(i));
    child.text = "Level " + std::to_string(i);
    parent->children.push_back(std::move(child));
    parent = &parent->children.back();
  }
  const A11yTree too_deep =
      build_a11y_tree(too_root, LayoutRect{0.0, 0.0, 320.0, 240.0});
  CHECK(!too_deep.ok());
  CHECK(too_deep.error.has_value() &&
        too_deep.error->code == LayoutErrorCode::depth_limit);
}

void preorder_visits_siblings_before_grandchildren() {
  Node root = make_node("root");
  root.text = "Root";
  for (int i = 0; i < 3; ++i) {
    Node child = make_node("c" + std::to_string(i));
    child.text = "Child " + std::to_string(i);
    for (int j = 0; j < 2; ++j) {
      Node grandchild = make_node("c" + std::to_string(i) + "g" + std::to_string(j));
      grandchild.text = "Grandchild";
      child.children.push_back(std::move(grandchild));
    }
    root.children.push_back(std::move(child));
  }

  const A11yTree tree = build_a11y_tree(root, LayoutRect{0.0, 0.0, 320.0, 240.0});
  CHECK(tree.ok());
  const std::vector<std::string> expected = {"root", "c0", "c0g0", "c0g1", "c1",
                                             "c1g0", "c1g1", "c2", "c2g0", "c2g1"};
  CHECK(a11y_ids(tree) == expected);
}

void broken_layout_reports_an_error() {
  Node root = make_node("root");
  Node broken = make_node("broken", NodeType::BevelButton);
  broken.text = "Broken";
  broken.layout.constraints = {"broken.right = broken.left"};
  root.children = {broken};

  const A11yTree tree = build_a11y_tree(root, LayoutRect{0.0, 0.0, 100.0, 100.0});
  CHECK(!tree.ok());
  CHECK(tree.error.has_value());
  CHECK(!tree.root.has_value());
  CHECK(interactive_count(tree) == 0);
  CHECK(tree.error.has_value() &&
        tree.error->code == LayoutErrorCode::malformed_constraint);
  CHECK(tree.error.has_value() && tree.error->path == "broken.layout.constraints[0]");
}

void role_names_are_stable() {
  CHECK(std::string_view(a11y_role_name(A11yRole::Group)) == "Group");
  CHECK(std::string_view(a11y_role_name(A11yRole::Button)) == "Button");
  CHECK(std::string_view(a11y_role_name(A11yRole::Checkbox)) == "Checkbox");
  CHECK(std::string_view(a11y_role_name(A11yRole::ScrollBar)) == "ScrollBar");
  CHECK(std::string_view(a11y_role_name(A11yRole::TextField)) == "TextField");
  CHECK(std::string_view(a11y_role_name(A11yRole::RichText)) == "RichText");

  constexpr int kRoleCount = static_cast<int>(A11yRole::RichText) + 1;
  for (int i = 0; i < kRoleCount; ++i) {
    const char* name = a11y_role_name(static_cast<A11yRole>(i));
    CHECK(name != nullptr);
    CHECK(name != nullptr && *name != '\0');
  }
  CHECK(std::string_view(a11y_role_name(static_cast<A11yRole>(kRoleCount))).empty());
}

}  // namespace

int main() {
  every_node_type_maps_to_its_role();
  names_come_from_text_then_bind();
  bounds_match_the_layout_solver();
  unnamed_panels_collapse_without_losing_content();
  deep_tree_keeps_document_preorder();
  preorder_visits_siblings_before_grandchildren();
  broken_layout_reports_an_error();
  role_names_are_stable();
  if (failures != 0) {
    std::fprintf(stderr, "%d ui_a11y check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_a11y_test: all checks passed\n");
  return 0;
}
