// STU-08: hot reload patches. Asserts that the first revision lands as
// revision 1, that a later patch keeps the state entries it does not declare
// while updating the ones it does, that 100 consecutive patches preserve a
// value set by the first and end at revision 100, and that a patch whose
// layout fails is rejected without touching the previous root, state or
// revision.
#include "poko/studio/ui_hot_reload.hpp"

#include <cstdint>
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

Size fixed(std::int32_t px) {
  Size size;
  size.kind = SizeKind::Fixed;
  size.px = px;
  return size;
}

Node make_root(const std::string& id, const std::string& title_text) {
  Node root;
  root.id = id;
  root.type = NodeType::Panel;

  Node title;
  title.id = "title";
  title.type = NodeType::Label;
  title.text = title_text;
  title.layout.height = fixed(32);
  root.children.push_back(title);
  return root;
}

Node make_broken_root(const std::string& id) {
  Node root = make_root(id, "Broken");
  Node bad;
  bad.id = "bad";
  bad.type = NodeType::Label;
  bad.layout.constraints = {"bad.top == nope.height +"};
  root.children.push_back(bad);
  return root;
}

void test_first_apply() {
  HotReloadSession session;
  CHECK(session.revision() == 0);
  CHECK(session.state().empty());
  CHECK(session.state_value("score").empty());

  const Node root = make_root("root", "Shop");
  const HotReloadResult result = session.apply(root);
  CHECK(result.applied);
  CHECK(result.revision == 1);
  CHECK(!result.error.has_value());
  CHECK(session.revision() == 1);
  CHECK(session.root() == root);
  CHECK(session.state().empty());
}

void test_second_patch_keeps_undeclared_state() {
  HotReloadSession session;
  CHECK(session.apply(make_root("root_v1", "Shop")).applied);

  HotReloadPatch first;
  first.root = make_root("root_v2", "Shop v2");
  first.state = {{"score", "10"}, {"player", "Poko"}};
  const HotReloadResult first_result = session.apply(first);
  CHECK(first_result.applied);
  CHECK(first_result.revision == 2);
  CHECK(session.state_value("score") == "10");
  CHECK(session.state_value("player") == "Poko");
  CHECK(session.state_value("gold").empty());

  HotReloadPatch second;
  second.root = make_root("root_v3", "Shop v3");
  second.state = {{"score", "25"}};
  const HotReloadResult second_result = session.apply(second);
  CHECK(second_result.applied);
  CHECK(second_result.revision == 3);
  CHECK(session.state_value("score") == "25");
  CHECK(session.state_value("player") == "Poko");
  CHECK(session.root() == second.root);

  // state() is ordered by name, not by the order patches declared entries.
  CHECK(session.state().size() == 2);
  if (session.state().size() == 2) {
    CHECK(session.state()[0].name == "player");
    CHECK(session.state()[1].name == "score");
  }

  // A name repeated in one patch takes its last value.
  HotReloadPatch duplicates;
  duplicates.root = make_root("root_v4", "Shop v4");
  duplicates.state = {{"score", "30"}, {"score", "40"}};
  CHECK(session.apply(duplicates).applied);
  CHECK(session.state_value("score") == "40");

  // A bare document apply keeps the live state too.
  CHECK(session.apply(make_root("root_v5", "Shop v5")).applied);
  CHECK(session.revision() == 5);
  CHECK(session.state_value("score") == "40");
  CHECK(session.state_value("player") == "Poko");
}

void test_hundred_patches_preserve_state() {
  HotReloadSession session;

  HotReloadPatch first;
  first.root = make_root("root0", "Shop 0");
  first.state = {{"draft", "hello"}};
  const HotReloadResult first_result = session.apply(first);
  CHECK(first_result.applied);
  CHECK(first_result.revision == 1);
  CHECK(session.state_value("draft") == "hello");

  bool every_patch_applied = true;
  bool every_revision_advanced = true;
  bool draft_survived = true;
  bool declared_value_updated = true;
  for (int i = 1; i < 100; ++i) {
    HotReloadPatch patch;
    patch.root = make_root("root" + std::to_string(i), "Shop " + std::to_string(i));
    patch.state = {{"frame", std::to_string(i)}};

    const HotReloadResult result = session.apply(patch);
    const auto expected_revision = static_cast<std::uint32_t>(i + 1);
    const std::string expected_frame = std::to_string(i);

    every_patch_applied = every_patch_applied && result.applied;
    every_revision_advanced = every_revision_advanced &&
                              result.revision == expected_revision &&
                              session.revision() == expected_revision;
    draft_survived = draft_survived && session.state_value("draft") == "hello";
    declared_value_updated =
        declared_value_updated &&
        session.state_value("frame") == std::string_view{expected_frame};
  }

  CHECK(every_patch_applied);
  CHECK(every_revision_advanced);
  CHECK(draft_survived);
  CHECK(declared_value_updated);
  CHECK(session.revision() == 100);
  CHECK(session.root().id == "root99");
  CHECK(!session.root().children.empty());
  if (!session.root().children.empty()) {
    CHECK(session.root().children[0].text == "Shop 99");
  }
  CHECK(session.state_value("draft") == "hello");
  CHECK(session.state_value("frame") == "99");
}

void test_broken_patch_is_rejected_atomically() {
  HotReloadSession session;

  HotReloadPatch good;
  good.root = make_root("root", "Shop");
  good.state = {{"score", "10"}, {"draft", "hello"}};
  CHECK(session.apply(good).applied);
  CHECK(session.revision() == 1);

  const Node previous_root = session.root();
  const std::vector<StateEntry> previous_state = session.state();

  HotReloadPatch broken;
  broken.root = make_broken_root("broken");
  broken.state = {{"score", "999"}, {"newKey", "leak"}};
  const HotReloadResult result = session.apply(broken);
  CHECK(!result.applied);
  CHECK(result.revision == 1);
  CHECK(result.error.has_value());
  CHECK(result.error->code == LayoutErrorCode::malformed_constraint);
  CHECK(!result.error->path.empty());
  CHECK(session.revision() == 1);
  CHECK(session.root() == previous_root);
  CHECK(session.state() == previous_state);
  CHECK(session.state_value("score") == "10");
  CHECK(session.state_value("newKey").empty());

  // The Node overload validates the same way and rejects identically.
  const HotReloadResult node_result = session.apply(make_broken_root("broken2"));
  CHECK(!node_result.applied);
  CHECK(node_result.revision == 1);
  CHECK(node_result.error.has_value());
  CHECK(session.revision() == 1);
  CHECK(session.root() == previous_root);
  CHECK(session.state() == previous_state);

  // The rejected patch left the session usable for the next valid save.
  HotReloadPatch recovered;
  recovered.root = make_root("root2", "Shop 2");
  recovered.state = {{"score", "11"}};
  const HotReloadResult recovered_result = session.apply(recovered);
  CHECK(recovered_result.applied);
  CHECK(recovered_result.revision == 2);
  CHECK(session.state_value("score") == "11");
  CHECK(session.state_value("draft") == "hello");
}

}  // namespace

int main() {
  test_first_apply();
  test_second_patch_keeps_undeclared_state();
  test_hundred_patches_preserve_state();
  test_broken_patch_is_rejected_atomically();
  if (failures != 0) {
    std::fprintf(stderr, "ui_hot_reload_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_hot_reload_test: all checks passed\n");
  return 0;
}
