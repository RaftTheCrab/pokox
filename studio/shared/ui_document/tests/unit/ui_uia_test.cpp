// LOC-09: Windows UI Automation mapping. Asserts the control type id for every
// accessibility role, the pattern mask and pattern id per role, single-pattern
// names, whole-pixel rectangle conversion (rounding, negative extents,
// non-finite and out-of-range boxes), 1:1 tree correspondence with the
// accessibility tree, name/description/value/visibility propagation, document
// pre-order, the broken-layout error contract, and — on Windows — that the
// model's ids equal the SDK's constants and RECT conversion matches.
#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_uia.hpp"
#if defined(_WIN32)
#include "poko/studio/ui_uia_win32.hpp"
#endif

#include <array>
#include <cstdint>
#include <cstdio>
#include <limits>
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
using poko::studio::LayoutRect;
using poko::studio::Node;
using poko::studio::NodeType;
using poko::studio::UiaElement;
using poko::studio::UiaPattern;
using poko::studio::UiaRect;
using poko::studio::UiaTree;
using poko::studio::has_pattern;
using poko::studio::uia_control_type_id;
using poko::studio::uia_pattern_id;
using poko::studio::uia_pattern_name;
using poko::studio::uia_patterns;
using poko::studio::uia_rect;

constexpr std::array<A11yRole, 24> kAllRoles = {
    A11yRole::Group,      A11yRole::Text,       A11yRole::Button,    A11yRole::Checkbox,
    A11yRole::Radio,      A11yRole::ComboBox,   A11yRole::Slider,    A11yRole::ProgressBar,
    A11yRole::ScrollBar,  A11yRole::List,       A11yRole::ListItem,  A11yRole::Grid,
    A11yRole::TabList,    A11yRole::Tab,        A11yRole::Tooltip,   A11yRole::Dialog,
    A11yRole::Window,     A11yRole::TitleBar,   A11yRole::TextField, A11yRole::MenuBar,
    A11yRole::Menu,       A11yRole::Pane,       A11yRole::Image,     A11yRole::RichText,
};

void test_control_types() {
  constexpr std::array<std::int32_t, 24> expected = {
      50026, 50020, 50000, 50002, 50013, 50003, 50015, 50012,
      50014, 50008, 50007, 50028, 50018, 50019, 50022, 50032,
      50032, 50037, 50004, 50010, 50009, 50033, 50006, 50030,
  };
  for (std::size_t i = 0; i < kAllRoles.size(); ++i) {
    CHECK(uia_control_type_id(kAllRoles[i]) == expected[i]);
  }
  CHECK(uia_control_type_id(static_cast<A11yRole>(250)) == 50025);
  CHECK(uia_patterns(static_cast<A11yRole>(250)) == 0);
}

void test_patterns() {
  constexpr std::uint32_t kInvoke = static_cast<std::uint32_t>(UiaPattern::invoke);
  constexpr std::uint32_t kToggle = static_cast<std::uint32_t>(UiaPattern::toggle);
  constexpr std::uint32_t kItem = static_cast<std::uint32_t>(UiaPattern::selection_item);
  constexpr std::uint32_t kExpand = static_cast<std::uint32_t>(UiaPattern::expand_collapse);
  constexpr std::uint32_t kValue = static_cast<std::uint32_t>(UiaPattern::value);
  constexpr std::uint32_t kRange = static_cast<std::uint32_t>(UiaPattern::range_value);
  constexpr std::uint32_t kScroll = static_cast<std::uint32_t>(UiaPattern::scroll);
  constexpr std::uint32_t kSelection = static_cast<std::uint32_t>(UiaPattern::selection);
  constexpr std::uint32_t kWindow = static_cast<std::uint32_t>(UiaPattern::window);
  constexpr std::uint32_t kText = static_cast<std::uint32_t>(UiaPattern::text);

  CHECK(uia_patterns(A11yRole::Group) == 0);
  CHECK(uia_patterns(A11yRole::Text) == kText);
  CHECK(uia_patterns(A11yRole::Button) == kInvoke);
  CHECK(uia_patterns(A11yRole::Checkbox) == kToggle);
  CHECK(uia_patterns(A11yRole::Radio) == kItem);
  CHECK(uia_patterns(A11yRole::ComboBox) == (kExpand | kValue | kSelection));
  CHECK(uia_patterns(A11yRole::Slider) == kRange);
  CHECK(uia_patterns(A11yRole::ProgressBar) == kRange);
  CHECK(uia_patterns(A11yRole::ScrollBar) == (kRange | kScroll));
  CHECK(uia_patterns(A11yRole::List) == (kSelection | kScroll));
  CHECK(uia_patterns(A11yRole::ListItem) == (kItem | kInvoke));
  CHECK(uia_patterns(A11yRole::Grid) == (kSelection | kScroll));
  CHECK(uia_patterns(A11yRole::TabList) == kSelection);
  CHECK(uia_patterns(A11yRole::Tab) == (kItem | kInvoke));
  CHECK(uia_patterns(A11yRole::Tooltip) == kText);
  CHECK(uia_patterns(A11yRole::Dialog) == kWindow);
  CHECK(uia_patterns(A11yRole::Window) == kWindow);
  CHECK(uia_patterns(A11yRole::TitleBar) == 0);
  CHECK(uia_patterns(A11yRole::TextField) == (kValue | kText));
  CHECK(uia_patterns(A11yRole::MenuBar) == 0);
  CHECK(uia_patterns(A11yRole::Menu) == kExpand);
  CHECK(uia_patterns(A11yRole::Pane) == 0);
  CHECK(uia_patterns(A11yRole::Image) == 0);
  CHECK(uia_patterns(A11yRole::RichText) == (kText | kValue));

  CHECK(has_pattern(uia_patterns(A11yRole::ComboBox), UiaPattern::expand_collapse));
  CHECK(!has_pattern(uia_patterns(A11yRole::ComboBox), UiaPattern::invoke));
  CHECK(has_pattern(uia_patterns(A11yRole::TextField), UiaPattern::value));
}

void test_pattern_ids_and_names() {
  CHECK(uia_pattern_id(UiaPattern::invoke) == 10000);
  CHECK(uia_pattern_id(UiaPattern::selection) == 10001);
  CHECK(uia_pattern_id(UiaPattern::value) == 10002);
  CHECK(uia_pattern_id(UiaPattern::range_value) == 10003);
  CHECK(uia_pattern_id(UiaPattern::scroll) == 10004);
  CHECK(uia_pattern_id(UiaPattern::expand_collapse) == 10005);
  CHECK(uia_pattern_id(UiaPattern::window) == 10009);
  CHECK(uia_pattern_id(UiaPattern::selection_item) == 10010);
  CHECK(uia_pattern_id(UiaPattern::text) == 10014);
  CHECK(uia_pattern_id(UiaPattern::toggle) == 10015);
  CHECK(uia_pattern_id(UiaPattern::none) == 0);
  CHECK(uia_pattern_id(static_cast<UiaPattern>(
            static_cast<std::uint32_t>(UiaPattern::invoke) |
            static_cast<std::uint32_t>(UiaPattern::toggle))) == 0);

  CHECK(std::string_view(uia_pattern_name(static_cast<std::uint32_t>(UiaPattern::none))) ==
        "None");
  CHECK(std::string_view(uia_pattern_name(uia_patterns(A11yRole::Radio))) == "SelectionItem");
  CHECK(std::string_view(uia_pattern_name(uia_patterns(A11yRole::ListItem))).empty());
  CHECK(std::string_view(uia_pattern_name(uia_patterns(A11yRole::TextField))).empty());
  CHECK(std::string_view(uia_pattern_name(0x8000u)).empty());
}

void test_rect_conversion() {
  const auto plain = uia_rect(LayoutRect{.x = 10.4, .y = 20.6, .w = 100.5, .h = 50.5});
  CHECK(plain.left == 10);
  CHECK(plain.top == 21);
  CHECK(plain.right == 111);
  CHECK(plain.bottom == 71);

  const auto negative_origin = uia_rect(LayoutRect{.x = -5.0, .y = -7.0, .w = 10.0, .h = 10.0});
  CHECK(negative_origin.left == -5);
  CHECK(negative_origin.top == -7);
  CHECK(negative_origin.right == 5);
  CHECK(negative_origin.bottom == 3);

  const auto inverted = uia_rect(LayoutRect{.x = 10.0, .y = 10.0, .w = -4.0, .h = -4.0});
  CHECK(inverted.left == 10);
  CHECK(inverted.top == 10);
  CHECK(inverted.right == 10);
  CHECK(inverted.bottom == 10);

  const double nan = std::numeric_limits<double>::quiet_NaN();
  const double inf = std::numeric_limits<double>::infinity();
  CHECK(uia_rect(LayoutRect{.x = nan, .y = 0.0, .w = 1.0, .h = 1.0}) == UiaRect{});
  CHECK(uia_rect(LayoutRect{.x = 0.0, .y = 0.0, .w = inf, .h = 1.0}) == UiaRect{});

  const auto huge = uia_rect(LayoutRect{.x = 1e300, .y = 0.0, .w = 1e300, .h = 10.0});
  CHECK(huge.left == std::numeric_limits<std::int32_t>::max());
  CHECK(huge.right == std::numeric_limits<std::int32_t>::max());
  CHECK(huge.top == 0);
  CHECK(huge.bottom == 10);
}

Node make_node(std::string id, NodeType type) {
  Node node;
  node.id = std::move(id);
  node.type = type;
  return node;
}

void set_fixed(Node& node, int width, int height) {
  node.layout.width.kind = poko::studio::SizeKind::Fixed;
  node.layout.width.px = width;
  node.layout.height.kind = poko::studio::SizeKind::Fixed;
  node.layout.height.px = height;
}

std::vector<std::string> uia_ids(const UiaElement& node) {
  std::vector<std::string> ids;
  ids.push_back(node.id);
  for (const UiaElement& child : node.children) {
    for (std::string& id : uia_ids(child)) ids.push_back(std::move(id));
  }
  return ids;
}

void collect_a11y_ids(const A11yNode& node, std::vector<std::string>& out) {
  out.push_back(node.id);
  for (const A11yNode& child : node.children) collect_a11y_ids(child, out);
}

const UiaElement* find_uia(const UiaElement& node, std::string_view id) {
  if (node.id == id) return &node;
  for (const UiaElement& child : node.children) {
    if (const UiaElement* found = find_uia(child, id); found != nullptr) return found;
  }
  return nullptr;
}

void test_document_mapping() {
  Node root = make_node("window", NodeType::WindowFrame);
  set_fixed(root, 400, 300);

  Node title = make_node("title", NodeType::Label);
  title.text = "Poko";
  set_fixed(title, 200, 24);

  Node play = make_node("play", NodeType::BevelButton);
  play.text = "Play";
  play.events.push_back(poko::studio::EventBinding{.event = "tap", .handler = "go"});
  set_fixed(play, 120, 40);

  Node name = make_node("name", NodeType::GlossInput);
  name.bind_two_way = "@state.name";
  name.visible = "@state.editing";
  set_fixed(name, 160, 32);

  Node score = make_node("score", NodeType::Label);
  score.bind = "@state.score";
  set_fixed(score, 80, 24);

  Node panel = make_node("group", NodeType::Panel);
  panel.children.push_back(std::move(score));

  root.children.push_back(std::move(title));
  root.children.push_back(std::move(play));
  root.children.push_back(std::move(name));
  root.children.push_back(std::move(panel));

  const A11yTree a11y = poko::studio::build_a11y_tree(root, LayoutRect{.x = 0, .y = 0, .w = 400, .h = 300});
  CHECK(a11y.ok());
  const UiaTree uia = poko::studio::build_uia_tree(a11y);
  CHECK(uia.ok());
  CHECK(uia.root.has_value());
  if (!uia.root.has_value() || !a11y.root.has_value()) return;

  std::vector<std::string> a11y_order;
  collect_a11y_ids(*a11y.root, a11y_order);
  CHECK(uia_ids(*uia.root) == a11y_order);
  CHECK(uia.root->children.size() == 4);  // the unnamed panel collapsed into its parent

  const UiaElement* play_el = find_uia(*uia.root, "play");
  CHECK(play_el != nullptr);
  if (play_el != nullptr) {
    CHECK(play_el->control_type == 50000);
    CHECK(play_el->name == "Play");
    CHECK(has_pattern(play_el->patterns, UiaPattern::invoke));
    CHECK(play_el->focusable);
    CHECK(play_el->interactive);
    CHECK(play_el->bounds.left == 0);  // layout places it; exact x is the solver's
    CHECK(play_el->bounds.right >= play_el->bounds.left);
  }

  const UiaElement* name_el = find_uia(*uia.root, "name");
  CHECK(name_el != nullptr);
  if (name_el != nullptr) {
    CHECK(name_el->control_type == 50004);
    CHECK(name_el->value == "@state.name");
    CHECK(name_el->visible == "@state.editing");
    CHECK(has_pattern(name_el->patterns, UiaPattern::value));
    CHECK(has_pattern(name_el->patterns, UiaPattern::text));
  }

  const UiaElement* title_el = find_uia(*uia.root, "title");
  CHECK(title_el != nullptr);
  if (title_el != nullptr) {
    CHECK(title_el->control_type == 50020);
    CHECK(title_el->name == "Poko");
    CHECK(!title_el->interactive);
    CHECK(!title_el->focusable);
    CHECK(title_el->patterns == static_cast<std::uint32_t>(UiaPattern::text));
    CHECK(title_el->bounds == uia_rect(a11y.root->children[0].bounds));
  }

  const UiaElement* score_el = find_uia(*uia.root, "score");
  CHECK(score_el != nullptr);
  if (score_el != nullptr) CHECK(score_el->name == "@state.score");

  // The two-step and one-step entry points agree.
  const UiaTree direct = poko::studio::build_uia_tree(root, LayoutRect{.x = 0, .y = 0, .w = 400, .h = 300});
  CHECK(direct.root == uia.root);
}

void test_error_contract() {
  Node root = make_node("dupRoot", NodeType::Panel);
  set_fixed(root, 100, 100);
  root.children.push_back(make_node("same", NodeType::Label));
  root.children.push_back(make_node("same", NodeType::Label));

  const UiaTree tree = poko::studio::build_uia_tree(root, LayoutRect{.x = 0, .y = 0, .w = 100, .h = 100});
  CHECK(!tree.ok());
  CHECK(!tree.root.has_value());
  CHECK(tree.error.has_value());
  if (tree.error.has_value()) {
    CHECK(tree.error->code == poko::studio::LayoutErrorCode::duplicate_id);
  }

  A11yTree broken;
  broken.error = poko::studio::LayoutError{.code = poko::studio::LayoutErrorCode::unknown_node,
                                           .path = "root.layout.constraints[0]",
                                           .detail = "missing"};
  const UiaTree mapped = poko::studio::build_uia_tree(broken);
  CHECK(!mapped.ok());
  CHECK(mapped.error.has_value());
  CHECK(!mapped.root.has_value());
}

void test_win32_contract() {
#if defined(_WIN32)
  CHECK(poko::studio::uia_detail::sdk_ids_match);
  const RECT rect = poko::studio::uia_rect_to_rect(UiaRect{.left = 1, .top = 2, .right = 3, .bottom = 4});
  CHECK(rect.left == 1);
  CHECK(rect.top == 2);
  CHECK(rect.right == 3);
  CHECK(rect.bottom == 4);
#endif
}

}  // namespace

int main() {
  test_control_types();
  test_patterns();
  test_pattern_ids_and_names();
  test_rect_conversion();
  test_document_mapping();
  test_error_contract();
  test_win32_contract();

  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("all UI Automation mapping checks passed");
  return 0;
}
