#include "poko/render/pkui_pass.hpp"

#ifdef POKO_WITH_UI_SDL
#include "poko/render/arena_theme.hpp"
#include "poko/render/sdl_ui_renderer.hpp"
#endif

#include <cmath>
#include <cstdint>
#include <filesystem>
#include <map>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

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

#ifdef POKO_WITH_UI_SDL
namespace {

std::vector<std::uint8_t> read_font_bytes(const char* name) {
  const auto path = std::filesystem::path(POKO_SOURCE_DIR) / "assets" / "fonts" / name;
  std::ifstream file(path, std::ios::binary);
  if (!file) return {};
  return std::vector<std::uint8_t>(std::istreambuf_iterator<char>(file),
                                   std::istreambuf_iterator<char>());
}

bool near_probe(double a, double b) { return std::fabs(a - b) <= 1e-4; }

poko::studio::Theme make_theme() {
  return poko::render::arena_theme();
}

// RC-1 / AST-05: the SDL backend of the PKUI compositor. Atlas determinism,
// exact 9-slice and bevel geometry, and tessellation counts of a laid-out tree.
void check_ui_sdl_backend() {
  using namespace poko::render;
  using namespace poko::studio;

  // 1. The shipped Inter face rasterizes deterministically.
  const std::vector<std::uint8_t> regular_bytes = read_font_bytes("Inter-Regular.ttf");
  const std::vector<std::uint8_t> strong_bytes = read_font_bytes("Inter-SemiBold.ttf");
  CHECK(!regular_bytes.empty());
  CHECK(!strong_bytes.empty());
  std::string error;
  const auto atlas = FontAtlas::load(regular_bytes, 32.0f, &error);
  CHECK(atlas.has_value());
  if (!atlas.has_value()) {
    std::fprintf(stderr, "atlas load failed: %s\n", error.c_str());
    return;
  }
  CHECK(atlas->metrics().ascent > 0.0f);
  CHECK(atlas->metrics().descent > 0.0f);
  CHECK(atlas->metrics().line_height >= 30);
  CHECK(atlas->coverage().size() ==
        static_cast<std::size_t>(atlas->metrics().atlas_width) *
            static_cast<std::size_t>(atlas->metrics().atlas_height));
  CHECK(atlas->find('A') != nullptr);
  CHECK(atlas->find(' ') != nullptr);
  CHECK(atlas->find(0x2713) != nullptr);
  CHECK(atlas->measure("POKOX") > 0.0f);
  const auto again = FontAtlas::load(regular_bytes, 32.0f);
  CHECK(again.has_value());
  if (again.has_value()) {
    CHECK(again->content_hash() == atlas->content_hash());
    CHECK(again->coverage() == atlas->coverage());
  }
  const auto larger = FontAtlas::load(regular_bytes, 48.0f);
  CHECK(larger.has_value());
  if (larger.has_value()) CHECK(larger->content_hash() != atlas->content_hash());
  const std::vector<std::uint8_t> junk(1024, 0x5A);
  CHECK(!FontAtlas::load(junk, 32.0f).has_value());

  // 2. Nine-slice vertex math.
  NineSlice slice;
  slice.left = 8;
  slice.top = 6;
  slice.right = 8;
  slice.bottom = 6;
  std::vector<UiQuad> quads;
  nine_slice_quads(10.0, 20.0, 100.0, 50.0, slice, 32, 32, UiColor{}, &quads);
  CHECK(quads.size() == 9);
  if (quads.size() == 9) {
    CHECK(near_probe(quads[0].x0, 10.0) && near_probe(quads[0].x1, 18.0));
    CHECK(near_probe(quads[1].x0, 18.0) && near_probe(quads[1].x1, 102.0));
    CHECK(near_probe(quads[2].x0, 102.0) && near_probe(quads[2].x1, 110.0));
    CHECK(near_probe(quads[0].y0, 20.0) && near_probe(quads[0].y1, 26.0));
    CHECK(near_probe(quads[3].y0, 26.0) && near_probe(quads[3].y1, 64.0));
    CHECK(near_probe(quads[0].u1, 0.25) && near_probe(quads[1].u1, 0.75));
    CHECK(near_probe(quads[0].v1, 6.0 / 32.0) && near_probe(quads[3].v1, 26.0 / 32.0));
    CHECK(quads[0].textured);
  }
  quads.clear();
  nine_slice_quads(0.0, 0.0, 10.0, 10.0, slice, 32, 32, UiColor{}, &quads);
  CHECK(quads.size() == 4);
  for (const auto& quad : quads) {
    CHECK(quad.x1 <= 10.0f + 1e-4f && quad.y1 <= 10.0f + 1e-4f);
  }

  // 3. Bevel geometry: five quads, exact strips.
  quads.clear();
  bevel_quads(0.0, 0.0, 100.0, 40.0, 3.0, UiColor{200, 200, 200, 255},
              UiColor{100, 100, 100, 255}, UiColor{40, 40, 40, 255}, &quads);
  CHECK(quads.size() == 5);
  if (quads.size() == 5) {
    CHECK(near_probe(quads[0].y1, 3.0));
    CHECK(near_probe(quads[1].y0, 37.0));
    CHECK(near_probe(quads[2].x1, 3.0));
    CHECK(near_probe(quads[3].x0, 97.0));
    CHECK(near_probe(quads[4].x0, 3.0) && near_probe(quads[4].y1, 37.0));
  }

  // 4. A laid-out tree tessellates to solid + glyph quads with a stable hash.
  const auto strong = FontAtlas::load(strong_bytes, 32.0f);
  CHECK(strong.has_value());
  if (!strong.has_value()) return;
  Node root;
  root.id = "root";
  root.type = NodeType::Panel;
  root.style.theme = "color.window";
  Node button;
  button.id = "play";
  button.type = NodeType::BevelButton;
  button.text = "PLAY";
  button.font = "Inter SemiBold";
  button.layout.anchor = Anchor::Center;
  button.layout.width = Size{SizeKind::Fixed, 200, 0};
  button.layout.height = Size{SizeKind::Fixed, 56, 0};
  root.children.push_back(button);

  const LayoutResult layout = solve_layout(root, LayoutRect{0.0, 0.0, 800.0, 600.0});
  CHECK(layout.ok());
  CHECK(layout.bounds_of("play") != nullptr);
  const Theme theme = make_theme();
  UiRenderInputs inputs{layout, theme, *atlas, *strong, {}, {}, "play", std::string{}};
  UiDrawList list;
  tessellate_ui(inputs, &list);
  CHECK(list.solid_quads() == 10);  // panel + bevel 5 + focus ring 4
  CHECK(list.textured_quads() == 4);
  CHECK(list.quads.size() == 14);
  UiDrawList repeat;
  tessellate_ui(inputs, &repeat);
  CHECK(repeat.mesh_hash() == list.mesh_hash());
  inputs.text["play"] = "GO";
  UiDrawList shorter;
  tessellate_ui(inputs, &shorter);
  CHECK(shorter.solid_quads() == 10);
  CHECK(shorter.textured_quads() == 2);
  inputs.focused_id.clear();
  inputs.text.erase("play");
  UiDrawList unfocused;
  tessellate_ui(inputs, &unfocused);
  CHECK(unfocused.solid_quads() == 6);
}

const bool g_ui_sdl_checks_ran = [] {
  check_ui_sdl_backend();
  return true;
}();

}  // namespace
#endif  // POKO_WITH_UI_SDL

int main() {
  using namespace poko::render;
  using namespace poko::studio;
  using namespace poko::resource;

  const char* doc_json = R"({
    "id": "root",
    "type": "Panel",
    "layout": { "anchor": "Stretch", "width": "fill", "height": "fill" },
    "style": { "theme": "classic", "bevel": true, "padding": 0 },
    "children": [
      {
        "id": "title",
        "type": "Label",
        "layout": { "anchor": "TopLeft", "width": 240, "height": 28 },
        "text": "PokoX Arena"
      },
      {
        "id": "playBtn",
        "type": "BevelButton",
        "layout": { "anchor": "Center", "width": "20%", "height": 44 },
        "style": { "bevel": true },
        "text": "Play",
        "events": { "onClick": "onPlay" }
      },
      {
        "id": "hpBar",
        "type": "ProgressBar",
        "layout": { "anchor": "Bottom", "width": "50%", "height": 18 }
      }
    ]
  })";

  const UiDocResult parsed = parse_ui_document(doc_json);
  if (!parsed.ok() && parsed.error.has_value()) {
    std::fprintf(stderr, "parse error: %s: %s\n",
                 parsed.error->path.c_str(), parsed.error->detail.c_str());
  }
  CHECK(parsed.ok());

  const BinaryDocument blob = compile_document(parsed.document.root);
  CHECK(!blob.bytes.empty());

  PkuiPass pass;
  std::string err;

  // 1. Fail-closed on truncated PKUI blob.
  std::vector<std::uint8_t> truncated(blob.bytes.begin(), blob.bytes.begin() + 8);
  CHECK(!pass.load_pkui(truncated, &err));
  CHECK(!err.empty());
  CHECK(!pass.has_document());

  // 2. Load valid PKUI blob + register AST-05 font glyphs.
  CHECK(pass.load_pkui(blob.bytes, &err));
  CHECK(pass.has_document());
  CHECK(pass.document_hash() == blob.hash);

  FontSource face;
  face.source_hash = "pkui-test";
  face.coverage = {{U' ', U'~'}, {kTofuCodepoint, kTofuCodepoint}};
  FontTextInput text_in;
  text_in.ui_strings = {"PokoX Arena", "Play"};
  const SdfFontPlan font_plan = build_sdf_font_plan(face, text_in);
  CHECK(font_plan.ok());
  pass.set_font_glyphs(font_plan.slots);

  // 3. Build frame at 1280x720.
  CHECK(pass.set_viewport(1280.0, 720.0));
  PkuiFrameMesh mesh_1x;
  CHECK(pass.build_frame(mesh_1x));
  CHECK(!mesh_1x.vertices.empty());
  CHECK(!mesh_1x.indices.empty());
  CHECK(mesh_1x.batches.size() == 1);

  // Verify MSDF text vertices (mode == 1) were emitted.
  bool saw_msdf = false;
  for (const auto& v : mesh_1x.vertices) {
    if (v.mode == 1u) { saw_msdf = true; break; }
  }
  CHECK(saw_msdf);

  // 4. 2x viewport scaling check on percent-width button.
  const LayoutRect* btn_1x_ptr = pass.layout().bounds_of("playBtn");
  CHECK(btn_1x_ptr != nullptr);
  const LayoutRect btn_1x = btn_1x_ptr ? *btn_1x_ptr : LayoutRect{};
  CHECK(pass.set_viewport(2560.0, 1440.0));
  const LayoutRect* btn_2x = pass.layout().bounds_of("playBtn");
  CHECK(btn_2x != nullptr);
  if (btn_1x_ptr && btn_2x) {
    CHECK(btn_2x->w == btn_1x.w * 2.0);
  }

  // 5. Pointer click + PadState activation route to "onPlay".
  CHECK(pass.set_viewport(1280.0, 720.0));
  const LayoutRect* btn = pass.layout().bounds_of("playBtn");
  CHECK(btn != nullptr);
  if (btn) {
    const PkuiEventOutput click_ev =
        pass.pointer_click(btn->x + btn->w * 0.5, btn->y + btn->h * 0.5);
    CHECK(click_ev.activated);
    CHECK(click_ev.node_id == "playBtn");
    CHECK(click_ev.handler == "onPlay");
  }

  PadState pad;
  pad.confirm = true;
  const PkuiEventOutput pad_ev = pass.step_pad(pad);
  CHECK(pad_ev.activated);
  CHECK(pad_ev.node_id == "playBtn");
  CHECK(pad_ev.handler == "onPlay");

  // 6. Theme switching ("flat") updates palette cleanly.
  CHECK(pass.set_theme_by_id("flat"));
  CHECK(pass.palette().window.r == 0x1E);

  // 7. FrameGraph pass registration & compile.
  FrameGraph fg;
  CHECK(fg.import_resource("scene_color") == FrameGraphError::none);
  bool ran = false;
  CHECK(pass.register_frame_graph_pass(fg, "scene_color", "final_color", [&]() { ran = true; }) ==
        FrameGraphError::none);
  const auto plan = fg.compile();
  CHECK(plan.error == FrameGraphError::none);
  const auto exec = fg.execute();
  CHECK(exec.error == FrameGraphError::none);
  CHECK(ran);

  // 8. Verify real game_viewport HUD (client/windows/ui/views/game_viewport/hud.ui.json).
  {
    const char* hud_paths[] = {
        "client/windows/ui/views/game_viewport/hud.ui.json",
        "../client/windows/ui/views/game_viewport/hud.ui.json",
    };
    std::string hud_text;
    for (const char* p : hud_paths) {
      std::ifstream in(p);
      if (in) {
        std::ostringstream ss;
        ss << in.rdbuf();
        hud_text = ss.str();
        break;
      }
    }
    if (!hud_text.empty()) {
      const UiDocResult hud_doc = parse_ui_document(hud_text);
      CHECK(hud_doc.ok());
      const BinaryDocument hud_blob = compile_document(hud_doc.document.root);
      PkuiPass hud_pass;
      CHECK(hud_pass.load_pkui(hud_blob.bytes));
      CHECK(hud_pass.set_viewport(1280.0, 720.0));
      PkuiFrameMesh hud_mesh;
      CHECK(hud_pass.build_frame(hud_mesh));
      CHECK(!hud_mesh.vertices.empty());
      const LayoutRect* pause_rect = hud_pass.layout().bounds_of("pauseBtn");
      CHECK(pause_rect != nullptr);
      if (pause_rect) {
        const auto ev = hud_pass.pointer_click(pause_rect->x + 10.0, pause_rect->y + 10.0);
        CHECK(ev.activated);
        CHECK(ev.handler == "onPauseToggle");
      }
    }
  }

  return g_failures == 0 ? 0 : 1;
}
