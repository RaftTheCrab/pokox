// STU-04: the maker's tree, inspector and undo stack. Asserts the tree
// helpers, the typed property grid, lock enforcement, every edit kind's undo
// and redo, and the acceptance gate: 1,000 edits undo exactly.
#include "poko/studio/ui_editor.hpp"

#include <cstdio>
#include <string>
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

UiDocument make_document() {
  UiDocument doc;
  doc.root.id = "root";
  doc.root.type = NodeType::Panel;

  Node a;
  a.id = "panel_a";
  a.type = NodeType::Panel;
  Node a1;
  a1.id = "label_a1";
  a1.type = NodeType::Label;
  a1.text = "hello";
  a.children.push_back(std::move(a1));

  Node b;
  b.id = "label_b";
  b.type = NodeType::Label;
  b.text = "world";

  doc.root.children.push_back(std::move(a));
  doc.root.children.push_back(std::move(b));
  return doc;
}

void test_tree_helpers() {
  const UiDocument doc = make_document();

  const auto root = find_node_path(doc.root, "root");
  const auto a = find_node_path(doc.root, "panel_a");
  const auto a1 = find_node_path(doc.root, "label_a1");
  const auto b = find_node_path(doc.root, "label_b");
  CHECK(root && root->empty());
  CHECK(a && *a == NodePath{0});
  CHECK((a1 && *a1 == NodePath{0, 0}));
  CHECK(b && *b == NodePath{1});
  CHECK(!find_node_path(doc.root, "nope"));

  CHECK(node_at(doc.root, *a1) == &doc.root.children[0].children[0]);
  CHECK(node_at(doc.root, NodePath{0, 7}) == nullptr);
  CHECK(node_count(doc.root) == 4);
  CHECK(tree_depth(doc.root) == 3);

  const std::vector<std::string> ids = tree_ids(doc.root);
  const std::vector<std::string> expected{"root", "panel_a", "label_a1", "label_b"};
  CHECK(ids == expected);
}

void test_property_grid() {
  UiDocument doc = make_document();
  Node& a = doc.root.children[0];

  CHECK(std::get<std::int32_t>(get_node_property(a, UiProperty::padding_left)) == 0);
  CHECK(set_node_property(a, UiProperty::padding_left, PropertyValue{std::int32_t{12}}));
  CHECK(a.style.padding.left == 12);
  CHECK(std::get<std::int32_t>(get_node_property(a, UiProperty::padding_left)) == 12);

  // Invalid values are rejected and leave the node untouched.
  CHECK(!set_node_property(a, UiProperty::padding_left, PropertyValue{std::int32_t{-1}}));
  CHECK(a.style.padding.left == 12);
  CHECK(!set_node_property(a, UiProperty::width, PropertyValue{Size{SizeKind::Percent, 0, 150}}));
  CHECK(!set_node_property(a, UiProperty::text, PropertyValue{std::int32_t{5}}));
  CHECK(!set_node_property(a, UiProperty::anchor, PropertyValue{std::string{"Center"}}));

  CHECK(set_node_property(a, UiProperty::width, PropertyValue{Size{SizeKind::Percent, 0, 50}}));
  CHECK(a.layout.width.kind == SizeKind::Percent && a.layout.width.percent == 50);

  CHECK(set_node_property(a, UiProperty::anchor, PropertyValue{Anchor::Center}));
  CHECK(a.layout.anchor == Anchor::Center);

  // min/max start empty, accept a size, and clear again through monostate.
  CHECK(std::holds_alternative<std::monostate>(get_node_property(a, UiProperty::min_width)));
  CHECK(set_node_property(a, UiProperty::min_width, PropertyValue{Size{SizeKind::Fixed, 40, 0}}));
  CHECK(a.layout.min_width && a.layout.min_width->px == 40);
  CHECK(set_node_property(a, UiProperty::min_width, PropertyValue{std::monostate{}}));
  CHECK(!a.layout.min_width);

  // Reading a nine-slice inset that was never set reports 0; setting one
  // materializes the slice.
  CHECK(!a.style.nine_slice);
  CHECK(std::get<std::int32_t>(get_node_property(a, UiProperty::nine_slice_top)) == 0);
  CHECK(set_node_property(a, UiProperty::nine_slice_top, PropertyValue{std::int32_t{7}}));
  CHECK(a.style.nine_slice && a.style.nine_slice->top == 7);

  CHECK(set_node_property(a, UiProperty::text, PropertyValue{std::string{"hi"}}));
  CHECK(a.text == "hi");
  CHECK(set_node_property(a, UiProperty::columns, PropertyValue{std::int32_t{4}}));
  CHECK(a.columns == 4);
}

void test_locks() {
  UiEditor editor(make_document());
  CHECK(editor.set_locked("label_b", true));
  CHECK(editor.is_locked("label_b"));
  CHECK(!editor.set_locked("nope", true));

  CHECK(!editor.set_property("label_b", UiProperty::text, PropertyValue{std::string{"x"}}));
  CHECK(!editor.rename_node("label_b", "label_z"));
  CHECK(!editor.remove_node("label_b"));
  CHECK(!editor.reparent_node("label_b", "panel_a"));
  CHECK(!editor.add_node("label_b", Node{}));

  // Nothing moved.
  CHECK(editor.document() == make_document());

  CHECK(editor.set_locked("label_b", false));
  CHECK(editor.set_property("label_b", UiProperty::text, PropertyValue{std::string{"x"}}));
  CHECK(editor.property("label_b", UiProperty::text) == PropertyValue{std::string{"x"}});
}

void test_add_remove_rename_undo() {
  UiEditor editor(make_document());

  Node tmp;
  tmp.id = "tmp";
  CHECK(editor.add_node("panel_a", std::move(tmp)));
  CHECK(node_count(editor.document().root) == 5);
  CHECK(editor.undo());
  CHECK(editor.document() == make_document());
  CHECK(editor.redo());
  CHECK(node_count(editor.document().root) == 5);
  CHECK((find_node_path(editor.document().root, "tmp") == NodePath{0, 1}));
  CHECK(editor.undo());
  CHECK(editor.document() == make_document());

  CHECK(editor.rename_node("panel_a", "panel_z"));
  CHECK(find_node_path(editor.document().root, "panel_z") == NodePath{0});
  CHECK(!find_node_path(editor.document().root, "panel_a"));
  CHECK(editor.undo());
  CHECK(editor.document() == make_document());

  // Renames reject duplicates and empty ids.
  CHECK(!editor.rename_node("panel_a", "label_b"));
  CHECK(!editor.rename_node("panel_a", ""));
}

void test_reparent() {
  UiEditor editor(make_document());
  const UiDocument original = editor.document();

  CHECK(editor.reparent_node("label_a1", "label_b"));
  CHECK((find_node_path(editor.document().root, "label_a1") == NodePath{1, 0}));
  CHECK(editor.undo());
  CHECK(editor.document() == original);
  CHECK(editor.redo());
  CHECK((find_node_path(editor.document().root, "label_a1") == NodePath{1, 0}));
  CHECK(editor.undo());
  CHECK(editor.document() == original);

  // Cycles and self-parenting are rejected; the root cannot be moved.
  CHECK(!editor.reparent_node("panel_a", "label_a1"));
  CHECK(!editor.reparent_node("panel_a", "panel_a"));
  CHECK(!editor.reparent_node("root", "panel_a"));
}

void test_undo_stack_basics() {
  UndoStack stack;
  stack.set_capacity(3);
  CHECK(stack.capacity() == 3);
  CHECK(!stack.can_undo() && !stack.can_redo());

  int value = 0;
  for (int i = 1; i <= 5; ++i) {
    UndoStack::Edit edit;
    edit.label = "e" + std::to_string(i);
    edit.redo = [&value, i] { value = i; };
    edit.undo = [&value] { value = 0; };
    stack.push(std::move(edit));
  }
  CHECK(stack.size() == 3);  // capacity: the two oldest fell off
  CHECK(stack.undo() && value == 0);
  CHECK(stack.can_redo());
  CHECK(stack.undo() && value == 0);
  CHECK(stack.redo() && value == 4);
  CHECK(stack.undo());
  CHECK(stack.can_redo());
  UndoStack::Edit fresh;
  fresh.label = "fresh";
  stack.push(std::move(fresh));
  CHECK(!stack.can_redo());
  CHECK(stack.can_undo());
  stack.clear();
  CHECK(!stack.can_undo() && !stack.can_redo());
}

void test_thousand_edits_undo_exactly() {
  UiEditor editor(make_document());
  const UiDocument original = editor.document();

  // One structural edit creates the node the loop renames and moves; the
  // loop adds the other 999, so the history holds exactly 1,000 edits.
  Node tmp;
  tmp.id = "tmp";
  CHECK(editor.add_node("root", std::move(tmp)));

  const Anchor anchors[] = {Anchor::TopLeft, Anchor::Center, Anchor::Stretch};
  std::string tmp_name = "tmp";

  UiDocument at500;
  int done = 1;
  for (int i = 0; i < 999; ++i) {
    switch (i % 5) {
      case 0:
        CHECK(editor.set_property("panel_a", UiProperty::padding_left,
                                  PropertyValue{static_cast<std::int32_t>(i + 1)}));
        break;
      case 1:
        CHECK(editor.set_property("label_b", UiProperty::width,
                                  PropertyValue{Size{SizeKind::Fixed, i % 200, 0}}));
        break;
      case 2: {
        const std::string next = "tmp_" + std::to_string(i);
        CHECK(editor.rename_node(tmp_name, next));
        tmp_name = next;
        break;
      }
      case 3:
        CHECK(editor.reparent_node(tmp_name, i % 2 == 0 ? "root" : "panel_a"));
        break;
      case 4:
        CHECK(editor.set_property(
            "label_b", UiProperty::anchor,
            PropertyValue{anchors[(static_cast<std::size_t>(i / 5) + 1) % 3]}));
        break;
    }
    ++done;
    if (done == 500) at500 = editor.document();
  }
  CHECK(done == 1000);

  const UiDocument after = editor.document();

  std::size_t undone = 0;
  while (editor.undo_stack().can_undo()) {
    CHECK(editor.undo());
    ++undone;
    if (undone == 500) CHECK(editor.document() == at500);
  }
  CHECK(undone == 1000);
  CHECK(editor.document() == original);
  CHECK(!editor.undo_stack().can_undo());

  std::size_t redone = 0;
  while (editor.undo_stack().can_redo()) {
    CHECK(editor.redo());
    ++redone;
  }
  CHECK(redone == 1000);
  CHECK(editor.document() == after);
  CHECK(editor.property("label_b", UiProperty::text) == PropertyValue{std::string{"world"}});
}

}  // namespace

int main() {
  test_tree_helpers();
  test_property_grid();
  test_locks();
  test_add_remove_rename_undo();
  test_reparent();
  test_undo_stack_basics();
  test_thousand_edits_undo_exactly();
  if (failures == 0) std::printf("ui_editor_test: all checks passed\n");
  return failures == 0 ? 0 : 1;
}
