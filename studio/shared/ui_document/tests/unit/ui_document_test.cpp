// STU-01: the typed `.ui.json` parser. The maker emits this schema; the
// solver (STU-02) consumes the parsed nodes, so the accepted shapes and the
// error locations are the contract asserted here.
#include "poko/studio/ui_document.hpp"

#include <cstdio>
#include <cstring>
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
using poko::studio::NodeType;
using poko::studio::SizeKind;
using poko::studio::UiDocErrorCode;
using poko::studio::UiDocResult;

UiDocResult parse(const char* text) { return poko::studio::parse_ui_document(text); }

bool has_error(const UiDocResult& result, UiDocErrorCode code) {
  return !result.ok() && result.error->code == code;
}

const char* kValidDoc = R"({
  "id": "root",
  "type": "Panel",
  "layout": {"anchor": "Stretch", "width": "fill", "height": "fill",
             "minWidth": 320, "constraints": ["title.left == 0"]},
  "style": {"theme": "default", "bevel": true, "padding": 8,
            "margin": {"left": 1, "top": 2, "right": 3, "bottom": 4},
            "nineSlice": {"image": "ui/frame.png", "left": 4, "top": 6, "right": 8, "bottom": 10}},
  "children": [
    {"id": "title", "type": "Label",
     "layout": {"anchor": "Top", "width": "72%", "height": 24, "offset": {"x": -4, "y": 12}},
     "text": "Hello", "bind": "@state.player_name",
     "events": {"clicked": "on_title"}}
  ]
})";

void valid_document_parses_to_typed_nodes() {
  const UiDocResult result = parse(kValidDoc);
  CHECK(result.ok());
  if (!result.ok()) return;
  CHECK(result.warnings.empty());

  const poko::studio::Node& root = result.document.root;
  CHECK(root.id == "root");
  CHECK(root.type == NodeType::Panel);
  CHECK(root.layout.anchor == Anchor::Stretch);
  CHECK(root.layout.width.kind == SizeKind::Fill);
  CHECK(root.layout.height.kind == SizeKind::Fill);
  CHECK(root.layout.min_width.has_value());
  CHECK(root.layout.min_width->kind == SizeKind::Fixed && root.layout.min_width->px == 320);
  CHECK(root.layout.constraints.size() == 1 && root.layout.constraints[0] == "title.left == 0");

  CHECK(root.style.theme == "default");
  CHECK(root.style.bevel);
  CHECK(root.style.padding.left == 8 && root.style.padding.top == 8);
  CHECK(root.style.padding.right == 8 && root.style.padding.bottom == 8);
  CHECK(root.style.margin.left == 1 && root.style.margin.top == 2);
  CHECK(root.style.margin.right == 3 && root.style.margin.bottom == 4);
  CHECK(root.style.nine_slice.has_value());
  if (!root.style.nine_slice) return;
  CHECK(root.style.nine_slice->image == "ui/frame.png");
  CHECK(root.style.nine_slice->left == 4 && root.style.nine_slice->top == 6 &&
        root.style.nine_slice->right == 8 && root.style.nine_slice->bottom == 10);

  CHECK(root.children.size() == 1);
  const poko::studio::Node& title = root.children[0];
  CHECK(title.id == "title");
  CHECK(title.type == NodeType::Label);
  CHECK(title.layout.anchor == Anchor::Top);
  CHECK(title.layout.width.kind == SizeKind::Percent && title.layout.width.percent == 72);
  CHECK(title.layout.height.kind == SizeKind::Fixed && title.layout.height.px == 24);
  CHECK(title.layout.offset.x.kind == SizeKind::Fixed && title.layout.offset.x.px == -4);
  CHECK(title.layout.offset.y.kind == SizeKind::Fixed && title.layout.offset.y.px == 12);
  CHECK(title.text == "Hello");
  CHECK(title.bind == "@state.player_name");
  CHECK(title.events.size() == 1);
  CHECK(title.events[0].event == "clicked" && title.events[0].handler == "on_title");
}

void node_type_names_round_trip() {
  for (int i = 0; i <= static_cast<int>(NodeType::ToastArea); ++i) {
    const auto type = static_cast<NodeType>(i);
    const char* name = poko::studio::node_type_name(type);
    CHECK(name != nullptr && *name != '\0');
    CHECK(poko::studio::node_type_from_name(name) == type);
  }
  CHECK(!poko::studio::node_type_from_name("Nope").has_value());
}

void malformed_documents_fail_with_a_code_and_path() {
  CHECK(has_error(parse(R"({"id":)"), UiDocErrorCode::invalid_json));
  CHECK(has_error(parse("[1]"), UiDocErrorCode::root_not_object));
  CHECK(has_error(parse(R"({"type": "Panel"})"), UiDocErrorCode::missing_id));
  CHECK(has_error(parse(R"({"id": "a", "type": "Nope"})"), UiDocErrorCode::unknown_type));
  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "layout": {"anchor": "Middle"}})"),
                  UiDocErrorCode::invalid_anchor));

  const UiDocResult fractional = parse(R"({"id": "a", "type": "Panel", "layout": {"width": 12.5}})");
  CHECK(has_error(fractional, UiDocErrorCode::invalid_size));
  if (fractional.error) CHECK(fractional.error->path == "root.layout.width");

  const UiDocResult over_percent = parse(R"({"id": "a", "type": "Panel", "layout": {"height": "101%"}})");
  CHECK(has_error(over_percent, UiDocErrorCode::invalid_size));

  const UiDocResult fill_min = parse(R"({"id": "a", "type": "Panel", "layout": {"minWidth": "fill"}})");
  CHECK(has_error(fill_min, UiDocErrorCode::invalid_size));

  const UiDocResult duplicate = parse(
      R"({"id": "a", "type": "Panel", "children": [{"id": "b", "type": "Label"}, {"id": "b", "type": "Label"}]})");
  CHECK(has_error(duplicate, UiDocErrorCode::duplicate_id));
  if (duplicate.error) CHECK(duplicate.error->path == "root.children[1].id");

  const UiDocResult bad_child_type = parse(
      R"({"id": "a", "type": "Panel", "children": [{"id": "b", "type": "Nope"}]})");
  CHECK(has_error(bad_child_type, UiDocErrorCode::unknown_type));
  if (bad_child_type.error) CHECK(bad_child_type.error->path == "root.children[0].type");

  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "text": 5})"),
                  UiDocErrorCode::invalid_property_type));
  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "children": {}})"),
                  UiDocErrorCode::invalid_property_type));
  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "columns": 1.5})"),
                  UiDocErrorCode::invalid_property_type));
  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "events": []})"),
                  UiDocErrorCode::invalid_events));
  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "events": {"clicked": ""}})"),
                  UiDocErrorCode::invalid_events));
  CHECK(has_error(parse(R"({"id": "a", "type": "Panel", "style": {"bevel": 1}})"),
                  UiDocErrorCode::invalid_style));
  CHECK(has_error(
      parse(R"({"id": "a", "type": "Panel", "style": {"nineSlice": {"image": "x", "left": 1, "top": 1, "right": 1}}})"),
      UiDocErrorCode::invalid_style));
}

void unknown_keys_warn_but_parse() {
  const UiDocResult result = parse(R"({"id": "a", "type": "Panel", "futureKey": 1})");
  CHECK(result.ok());
  CHECK(result.warnings.size() == 1);
  if (!result.warnings.empty())
    CHECK(result.warnings[0].find("root.futureKey") != std::string::npos);
}

}  // namespace

int main() {
  valid_document_parses_to_typed_nodes();
  node_type_names_round_trip();
  malformed_documents_fail_with_a_code_and_path();
  unknown_keys_warn_but_parse();
  if (failures != 0) {
    std::fprintf(stderr, "%d ui_document check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_document_test: all checks passed\n");
  return 0;
}
