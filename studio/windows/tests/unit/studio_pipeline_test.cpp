#include "poko/studio/project_publisher.hpp"

#include <cstdio>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)
}  // namespace

int main() {
  using namespace poko::studio;

  // 1. Author a scene in SceneEditor.
  SceneEditor scene;
  const auto player_id = scene.place_object("player", "mesh/player.pmes");
  CHECK(player_id != 0);
  CHECK(!scene.set_rule(player_id, "arena_rule"));

  // 2. Author UI in UiMakerSession + test hot-reload state preservation.
  UiMakerSession ui;
  std::string err;
  const char* hud_v1 = R"({
    "id": "hudRoot",
    "type": "Panel",
    "layout": { "anchor": "Stretch", "width": "fill", "height": "fill" },
    "children": [
      {
        "id": "scoreLbl",
        "type": "Label",
        "layout": { "anchor": "TopLeft", "width": 160, "height": 24 },
        "text": "Score: 0",
        "bind": "@state.score"
      }
    ]
  })";
  CHECK(ui.apply_ui_json(hud_v1, {{"score", "42"}}, {0, 0, 1280, 720}, &err));
  CHECK(ui.revision() == 1);
  CHECK(ui.state_value("score") == "42");
  CHECK(ui.has_document());

  // Hot-reload revision 2 without re-declaring "score" -> "42" must survive.
  const char* hud_v2 = R"({
    "id": "hudRoot",
    "type": "Panel",
    "layout": { "anchor": "Stretch", "width": "fill", "height": "fill" },
    "children": [
      {
        "id": "scoreLbl",
        "type": "Label",
        "layout": { "anchor": "TopLeft", "width": 200, "height": 28 },
        "text": "Score: 42",
        "bind": "@state.score"
      }
    ]
  })";
  CHECK(ui.apply_ui_json(hud_v2, {}, {0, 0, 1280, 720}, &err));
  CHECK(ui.revision() == 2);
  CHECK(ui.state_value("score") == "42");

  // 3. Build deterministic StudioBundle (.pkx + .pkb + PKUI + CIDs).
  const StudioBundle b1 = ProjectPublisher::build_bundle(scene, ui, 7);
  const StudioBundle b2 = ProjectPublisher::build_bundle(scene, ui, 7);
  CHECK(b1.ok);
  CHECK(b1.pkx_cid.size() == 64);
  CHECK(b1.pkb_hash.size() == 64);
  CHECK(b1.pkx_cid == b2.pkx_cid);
  CHECK(b1.pkb_hash == b2.pkb_hash);
  CHECK(!b1.pkx_bytes.empty());
  CHECK(!b1.pkui_bytes.empty());

  return g_failures == 0 ? 0 : 1;
}
