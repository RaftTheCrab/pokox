#include "poko/studio/scene_editor.hpp"
#include "poko/authority/pkb_schema.hpp"
#include "poko/scene/scene.hpp"

#include <cassert>
#include <filesystem>
#include <iostream>
#include <string>

namespace {

using poko::math::Fixed;
using poko::math::FixedVec3;
using poko::scene::Transform;
using poko::studio::EditorError;
using poko::studio::ExportResult;
using poko::studio::SceneEditor;

void test_place_rule_undo_and_export() {
  SceneEditor ed;
  assert(ed.document().root == 1);
  assert(ed.document().entities.size() == 1);

  Transform floor_xf;
  floor_xf.scale = FixedVec3{Fixed::from_int(10), Fixed::one(),
                             Fixed::from_int(10)};
  EditorError err;
  const std::uint32_t floor_id = ed.place_object(
      "arena_floor", "assets/arena_floor.pmes", floor_xf, std::nullopt, &err);
  assert(!err);
  assert(floor_id == 2);

  Transform pillar_xf;
  pillar_xf.translation = FixedVec3{Fixed::from_int(3), Fixed::from_int(1),
                                    Fixed::from_int(-2)};
  const std::uint32_t pillar_id = ed.place_object(
      "pillar_a", "assets/pillar.pmes", pillar_xf, std::nullopt, &err);
  assert(!err);
  assert(pillar_id == 3);

  // Set a Mute rule on the root and verify invalid rule names are rejected.
  assert(ed.set_rule(1, "bad rule!").code ==
         EditorError::Code::invalid_argument);
  assert(!ed.set_rule(1, "demo_arena_score"));
  assert(ed.find_entity(1)->rule == "demo_arena_score");

  // Undo/redo round-trip.
  assert(ed.can_undo());
  assert(ed.undo());
  assert(!ed.find_entity(1)->rule.has_value());
  assert(ed.can_redo());
  assert(ed.redo());
  assert(ed.find_entity(1)->rule == "demo_arena_score");

  // Root removal and missing-parent placement are refused.
  assert(ed.remove_object(1).code == EditorError::Code::cannot_remove_root);
  assert(ed.place_object("orphan", "m.pmes", {}, 999, &err) == 0);
  assert(err.code == EditorError::Code::not_found);

  // Export .pkx + .pkb and verify both round-trip cleanly.
  const ExportResult exp1 = ed.export_scene(42);
  const ExportResult exp2 = ed.export_scene(42);
  assert(!exp1.error);
  assert(exp1.pkx_bytes == exp2.pkx_bytes);
  assert(exp1.pkb_schema_text == exp2.pkb_schema_text);

  const std::string_view pkx_sv(
      reinterpret_cast<const char*>(exp1.pkx_bytes.data()),
      exp1.pkx_bytes.size());
  const poko::scene::Loaded loaded = poko::scene::load(pkx_sv);
  assert(!loaded.error);
  assert(loaded.document.entities.size() == 3);
  assert(loaded.document.entities[0].rule == "demo_arena_score");
  assert(loaded.document.entities[1].mesh == "assets/arena_floor.pmes");
  assert(loaded.document.entities[2].mesh == "assets/pillar.pmes");

  // Exported .pkb must load cleanly into PkbAuthority.
  poko::authority::PkbSchema pkb_schema;
  const poko::authority::PkbLoadError pkb_err =
      poko::authority::load_pkb_schema(exp1.pkb_schema_text, pkb_schema);
  assert(pkb_err.code == poko::authority::PkbLoadError::Code::none);
  assert(pkb_schema.seed == 42);
  assert(!pkb_schema.fields.empty());

  poko::authority::PkbAuthority auth(pkb_schema, 12345);
  assert(auth.projected_hash(0) != 0);
}

void test_export_to_directory_and_reload() {
  SceneEditor ed;
  EditorError err;
  const std::uint32_t box_id = ed.place_object(
      "goal_box", "assets/goal.pmes", {}, std::nullopt, &err);
  assert(!err);
  assert(box_id == 2);
  assert(!ed.set_rule(box_id, "goal_trigger"));

  const std::filesystem::path dir =
      std::filesystem::temp_directory_path() / "poko_stu_min_test";
  std::error_code ec;
  std::filesystem::remove_all(dir, ec);

  assert(!ed.export_to_directory(dir, "arena", 7));
  assert(std::filesystem::exists(dir / "arena.pkx"));
  assert(std::filesystem::exists(dir / "arena.pkb"));

  const poko::scene::Loaded loaded = poko::scene::load_file(dir / "arena.pkx");
  assert(!loaded.error);
  assert(loaded.document.entities.size() == 2);
  assert(loaded.document.entities[1].rule == "goal_trigger");

  std::filesystem::remove_all(dir, ec);
}

void test_run_rule_preview() {
  SceneEditor ed;
  const char* kDemoRule =
      "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
      "host 133 entity_transform(handle: i32, field: i32) -> i32\n"
      "host 134 entity_set_transform(handle: i32, x: i32, y: i32, z: i32, yaw: i32) -> i32\n"
      "fn tick(n: i32) -> i32 {\n"
      "  if entity_at(2, 0) == 0 { return 0; }\n"
      "  if entity_at(4, 0) == 0 { return 0; }\n"
      "  if entity_transform(entity_at(2, 0), 0) == entity_transform(entity_at(4, 0), 0) {\n"
      "    entity_set_transform(entity_at(4, 0), 0, 0, 0, 16384);\n"
      "    return 1;\n"
      "  }\n"
      "  return 0;\n"
      "}\n";

  // Without a rule assigned on root, preview fails closed.
  assert(!ed.run_rule_preview(kDemoRule, 3).ok);

  EditorError err;
  assert(ed.place_object("player", "assets/poko.pmes", {}, std::nullopt, &err) != 0 && !err);
  assert(ed.place_object("goal_pad", "assets/goal_pad.pmes", {}, std::nullopt, &err) != 0 && !err);
  assert(!ed.set_rule(1, "demo_arena_score"));

  const auto res = ed.run_rule_preview(kDemoRule, 4);
  assert(res.ok);
  assert(res.ticks_run == 4);
  assert(res.score == 4);
}

}  // namespace

int main() {
  test_place_rule_undo_and_export();
  test_export_to_directory_and_reload();
  test_run_rule_preview();
  std::cout << "scene_editor_test: all checks passed\n";
  return 0;
}
