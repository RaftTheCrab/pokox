// GAME-02: the Bakery screens. Loads the shipped `.ui.json` documents,
// resolves their bindings against the rule's `@state` table, lays them out at
// two viewports, and round-trips them through the binary format.

#include "poko/studio/ui_binary.hpp"
#include "poko/studio/ui_binding.hpp"
#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"
#include "poko/studio/ui_theme.hpp"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>

namespace {

using namespace poko::studio;

int failures = 0;

#define CHECK(cond)                                          \
  do {                                                       \
    if (!(cond)) {                                           \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
      ++failures;                                            \
    }                                                        \
  } while (0)

std::string read_file(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  std::ostringstream text;
  text << in.rdbuf();
  return text.str();
}

std::string screen_path(const char* name) {
  return std::string(POKO_SOURCE_DIR) + "/assets/ui/bakery/" + name;
}

bool near(double a, double b) { return std::fabs(a - b) < 1e-6; }

const Node* find_node(const Node& node, std::string_view id) {
  if (node.id == id) return &node;
  for (const Node& child : node.children)
    if (const Node* hit = find_node(child, id)) return hit;
  return nullptr;
}

// The Bakery rule owns the state table the screens bind to; read it from the
// shipped source so a rename fails here instead of at runtime.
MuteSymbols rule_symbols(const std::string& path) {
  MuteSymbols symbols;
  std::istringstream lines(read_file(path));
  std::string line;
  constexpr std::string_view prefix = "@state var ";
  while (std::getline(lines, line)) {
    const std::size_t start = line.find(prefix);
    if (start == std::string::npos) continue;
    const std::size_t name_start = start + prefix.size();
    const std::size_t colon = line.find(':', name_start);
    if (colon == std::string::npos) continue;
    const std::size_t type_start = line.find_first_not_of(' ', colon + 1);
    const std::size_t equals = line.find('=', type_start);
    if (type_start == std::string::npos || equals == std::string::npos) continue;
    std::string type = line.substr(type_start, equals - type_start);
    while (!type.empty() && type.back() == ' ') type.pop_back();
    symbols.state.push_back({line.substr(name_start, colon - name_start), type,
                             SymbolAuthority::client});
  }
  return symbols;
}

void check_bindings(const UiDocument& document, const MuteSymbols& symbols,
                    const char* screen) {
  const BindingResult result = resolve_bindings(document, symbols);
  CHECK(result.ok());
  CHECK(!result.bindings.empty());
  std::fprintf(stderr, "bindings resolved for %s: %zu\n", screen, result.bindings.size());
  for (const ResolvedBinding& binding : result.bindings)
    CHECK(binding.symbol_index < symbols.state.size());
}

void check_layout(const UiDocument& document, LayoutRect viewport, bool wide) {
  const LayoutResult result = solve_layout(document.root, viewport);
  CHECK(result.ok());
  const auto box = [&result](std::string_view id) { return result.bounds_of(id); };

  const LayoutRect* root = box("bakery_shop");
  const LayoutRect* tabs = box("tabs");
  const LayoutRect* shelf = box("shelf");
  const LayoutRect* buy = box("buy");
  const LayoutRect* upgrade = box("upgrade");
  if (!root || !tabs || !shelf || !buy || !upgrade) {
    std::fprintf(stderr, "FAIL: missing shop node at %s\n", wide ? "wide" : "narrow");
    ++failures;
    return;
  }

  CHECK(near(root->x, 0.0) && near(root->y, 0.0));
  CHECK(near(root->w, viewport.w) && near(root->h, viewport.h));

  // Tabs: three equal widths across the content box, flush left and right.
  const LayoutRect* tab_shop = box("tab_shop");
  const LayoutRect* tab_oven = box("tab_oven");
  const LayoutRect* tab_upgrades = box("tab_upgrades");
  if (!tab_shop || !tab_oven || !tab_upgrades) {
    ++failures;
    return;
  }
  CHECK(near(tab_shop->x, tabs->x));
  CHECK(near(tab_shop->w, tabs->w / 3.0));
  CHECK(near(tab_oven->x, tab_shop->x + tab_shop->w));
  CHECK(near(tab_upgrades->x, tab_oven->x + tab_oven->w));
  CHECK(near(tab_upgrades->x + tab_upgrades->w, tabs->x + tabs->w));
  CHECK(near(tab_shop->y, tabs->y) && near(tab_shop->h, tabs->h));

  // Grid: four columns of square cells, row-major, inside the shelf box.
  const LayoutRect* slot_1 = box("slot_1");
  const LayoutRect* slot_2 = box("slot_2");
  const LayoutRect* slot_4 = box("slot_4");
  const LayoutRect* slot_5 = box("slot_5");
  const LayoutRect* slot_8 = box("slot_8");
  if (!slot_1 || !slot_2 || !slot_4 || !slot_5 || !slot_8) {
    ++failures;
    return;
  }
  CHECK(near(slot_1->w, slot_1->h));
  CHECK(near(slot_1->x, shelf->x) && near(slot_1->y, shelf->y));
  CHECK(near(slot_2->x, slot_1->x + slot_1->w));
  CHECK(near(slot_4->y, slot_1->y));
  CHECK(near(slot_5->y, slot_1->y + slot_1->h));
  CHECK(near(slot_8->y, slot_5->y));
  for (const char* id : {"slot_1", "slot_4", "slot_5", "slot_8"}) {
    const LayoutRect* cell = box(id);
    CHECK(cell->x >= shelf->x - 1e-6 && cell->x + cell->w <= shelf->x + shelf->w + 1e-6);
    CHECK(cell->y >= shelf->y - 1e-6 && cell->y + cell->h <= shelf->y + shelf->h + 1e-6);
  }
  CHECK(slot_1->y + slot_1->h < buy->y);

  // Buttons: bottom corners inside the padded content box.
  CHECK(near(buy->x, root->x + 16.0));
  CHECK(near(buy->y + buy->h, root->y + root->h - 16.0));
  CHECK(near(upgrade->x + upgrade->w, root->x + root->w - 16.0));
  CHECK(near(upgrade->y, buy->y));

  // The same document solves to the same boxes twice.
  const LayoutResult again = solve_layout(document.root, viewport);
  CHECK(again.ok());
  CHECK(again.nodes.size() == result.nodes.size());
  for (std::size_t i = 0; i < result.nodes.size() && i < again.nodes.size(); ++i)
    CHECK(result.nodes[i].bounds == again.nodes[i].bounds);
}

void check_oven_layout(const UiDocument& document) {
  const LayoutRect viewport{0, 0, 1280, 720};
  const LayoutResult result = solve_layout(document.root, viewport);
  CHECK(result.ok());
  const auto box = [&result](std::string_view id) { return result.bounds_of(id); };
  const LayoutRect* progress = box("bake_progress");
  const LayoutRect* bake = box("bake");
  const LayoutRect* art = box("oven_art");
  if (!progress || !bake || !art) {
    ++failures;
    return;
  }
  CHECK(near(progress->x, 16.0 + (1280.0 - 32.0 - progress->w) / 2.0));
  CHECK(near(bake->y + bake->h, 720.0 - 16.0));
  CHECK(near(art->x + art->w, 1280.0 - 16.0));
  CHECK(progress->y + progress->h < art->y);
}

void check_binary(const UiDocument& document, const char* screen) {
  const BinaryDocument compiled = compile_document(document.root);
  const BinaryLoadResult loaded = load_document(compiled.bytes);
  if (!loaded.ok()) {
    std::fprintf(stderr, "FAIL: %s binary load\n", screen);
    ++failures;
    return;
  }
  CHECK(loaded.hash == compiled.hash);
  CHECK(*loaded.root == document.root);
}

}  // namespace

int main() {
  const std::string shop_text = read_file(screen_path("shop.ui.json"));
  const std::string oven_text = read_file(screen_path("oven.ui.json"));
  CHECK(!shop_text.empty());
  CHECK(!oven_text.empty());

  const UiDocResult shop = parse_ui_document(shop_text);
  const UiDocResult oven = parse_ui_document(oven_text);
  CHECK(shop.ok());
  CHECK(oven.ok());
  CHECK(shop.warnings.empty());
  CHECK(oven.warnings.empty());
  if (!shop.ok() || !oven.ok()) return 1;

  CHECK(shop.document.root.id == "bakery_shop");
  CHECK(shop.document.root.type == NodeType::Panel);
  const Node* tabs = find_node(shop.document.root, "tabs");
  CHECK(tabs != nullptr && tabs->type == NodeType::TabStrip);
  if (tabs != nullptr) {
    CHECK(tabs->children.size() == 3);
    for (const Node& tab : tabs->children) CHECK(tab.type == NodeType::BevelButton);
  }
  const Node* shelf = find_node(shop.document.root, "shelf");
  CHECK(shelf != nullptr && shelf->type == NodeType::InventoryGrid);
  if (shelf != nullptr) {
    CHECK(shelf->columns == 4);
    CHECK(shelf->list_source == "buns");
    CHECK(shelf->children.size() == 8);
  }
  const Node* buy = find_node(shop.document.root, "buy");
  const Node* upgrade = find_node(shop.document.root, "upgrade");
  CHECK(buy != nullptr && buy->type == NodeType::BevelButton);
  CHECK(upgrade != nullptr && upgrade->type == NodeType::BevelButton);
  if (buy != nullptr) CHECK(buy->events.size() == 1 && buy->events[0].handler == "buy");
  if (upgrade != nullptr) CHECK(upgrade->events.size() == 1 && upgrade->events[0].handler == "upgrade");
  const Node* buns = find_node(shop.document.root, "bun_count");
  const Node* level = find_node(shop.document.root, "level_label");
  CHECK(buns != nullptr && buns->bind == "buns");
  CHECK(level != nullptr && level->bind == "level");

  CHECK(oven.document.root.id == "bakery_oven");
  const Node* bake = find_node(oven.document.root, "bake");
  CHECK(bake != nullptr && bake->type == NodeType::BevelButton);
  if (bake != nullptr) CHECK(bake->events.size() == 1 && bake->events[0].handler == "click");

  // Every styled node names a theme that ships, and the theme's tokens resolve.
  const Theme* classic = theme_by_id("classic");
  CHECK(classic != nullptr);
  if (classic != nullptr) {
    CHECK(resolve_token(*classic, "color.panel").ok());
    CHECK(resolve_token(*classic, "space.l").ok());
  }
  for (const Node* root : {&shop.document.root, &oven.document.root}) {
    std::vector<const Node*> stack{root};
    while (!stack.empty()) {
      const Node* node = stack.back();
      stack.pop_back();
      if (!node->style.theme.empty()) CHECK(theme_by_id(node->style.theme) != nullptr);
      for (const Node& child : node->children) stack.push_back(&child);
    }
  }

  const MuteSymbols symbols = rule_symbols(std::string(POKO_SOURCE_DIR) +
                                           "/assets/rules/bakery_click.mute");
  CHECK(symbols.state.size() == 3);
  if (symbols.state.size() == 3) {
    CHECK(symbols.state[0].name == "buns" && symbols.state[0].type == "i32");
    CHECK(symbols.state[1].name == "level");
    CHECK(symbols.state[2].name == "clicks");
  }
  check_bindings(shop.document, symbols, "bakery_shop");
  check_bindings(oven.document, symbols, "bakery_oven");

  check_layout(shop.document, LayoutRect{0, 0, 1280, 720}, true);
  check_layout(shop.document, LayoutRect{0, 0, 960, 540}, false);
  check_oven_layout(oven.document);

  check_binary(shop.document, "bakery_shop");
  check_binary(oven.document, "bakery_oven");

  if (failures != 0) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("bakery screens: shop and oven parse, bind, lay out and round-trip\n");
  return 0;
}
