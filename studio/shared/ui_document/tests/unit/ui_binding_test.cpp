// STU-05: state binding to Mute symbols. Asserts name-to-index resolution for
// every binding field, the ServerOwned two-way rejection, visible-expression
// identifier scanning and the acceptance gate: renaming a Mute state field
// breaks the UI build until the binding is updated.
#include "poko/studio/ui_binding.hpp"

#include <cstdio>
#include <string>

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

MuteSymbols make_symbols() {
  MuteSymbols symbols;
  symbols.state.push_back({"score", "i32", SymbolAuthority::client});
  symbols.state.push_back({"items", "Array<Item>", SymbolAuthority::client});
  symbols.state.push_back({"search", "str", SymbolAuthority::client});
  symbols.state.push_back({"gold", "i32", SymbolAuthority::server_owned});
  return symbols;
}

Node node_with(const char* id, const char* bind, const char* two_way, const char* visible,
               const char* list_source) {
  Node node;
  node.id = id;
  node.bind = bind;
  node.bind_two_way = two_way;
  node.visible = visible;
  node.list_source = list_source;
  return node;
}

UiDocument make_document() {
  UiDocument doc;
  doc.root = node_with("root", "", "", "", "");
  doc.root.children.push_back(node_with("title", "score", "", "", ""));
  doc.root.children.push_back(node_with("searchBox", "", "search", "", ""));
  doc.root.children.push_back(node_with("itemGrid", "", "", "", "items"));
  doc.root.children.push_back(node_with("shopPanel", "", "", "gold > 0 and score < 10", ""));
  return doc;
}

void test_symbol_table() {
  const MuteSymbols symbols = make_symbols();
  CHECK(symbols.find("score") != nullptr);
  CHECK(symbols.find("score")->authority == SymbolAuthority::client);
  CHECK(symbols.find("gold") != nullptr);
  CHECK(symbols.find("gold")->authority == SymbolAuthority::server_owned);
  CHECK(symbols.find("nope") == nullptr);
  CHECK(symbols.index_of("items") == std::optional<std::size_t>{1});
  CHECK(symbols.index_of("nope") == std::nullopt);

  CHECK(binding_field_name(BindingField::bind) == "bind");
  CHECK(binding_field_name(BindingField::bind_two_way) == "bindTwoWay");
  CHECK(binding_field_name(BindingField::list_source) == "listSource");
  CHECK(binding_field_name(BindingField::visible) == "visible");
}

void test_resolve_all_fields() {
  const MuteSymbols symbols = make_symbols();
  const BindingResult result = resolve_bindings(make_document(), symbols);
  CHECK(result.ok());
  CHECK(result.errors.empty());

  // Pre-order: title.bind, searchBox.bindTwoWay, itemGrid.listSource, then the
  // two visible identifiers (gold, score) on shopPanel.
  CHECK(result.bindings.size() == 5);
  CHECK(result.bindings[0].node_id == "title");
  CHECK(result.bindings[0].field == BindingField::bind);
  CHECK(result.bindings[0].symbol_index == 0);
  CHECK(result.bindings[1].node_id == "searchBox");
  CHECK(result.bindings[1].field == BindingField::bind_two_way);
  CHECK(result.bindings[1].symbol_index == 2);
  CHECK(result.bindings[2].node_id == "itemGrid");
  CHECK(result.bindings[2].field == BindingField::list_source);
  CHECK(result.bindings[2].symbol_index == 1);
  CHECK(result.bindings[3].node_id == "shopPanel");
  CHECK(result.bindings[3].field == BindingField::visible);
  CHECK(result.bindings[3].symbol_index == 3);  // gold
  CHECK(result.bindings[4].node_id == "shopPanel");
  CHECK(result.bindings[4].field == BindingField::visible);
  CHECK(result.bindings[4].symbol_index == 0);  // score
}

void test_errors() {
  MuteSymbols symbols = make_symbols();
  UiDocument doc = make_document();
  doc.root.children[0].bind = "missing";
  doc.root.children[1].bind_two_way = "gold";  // ServerOwned: write rejected
  doc.root.children[3].visible = "gold > 0 and nope > 1 and nope < 2";

  const BindingResult result = resolve_bindings(doc, symbols);
  CHECK(!result.ok());
  CHECK(result.errors.size() == 3);
  CHECK(result.errors[0].code == BindingErrorCode::missing_symbol);
  CHECK(result.errors[0].node_id == "title");
  CHECK(result.errors[0].field == BindingField::bind);
  CHECK(result.errors[0].symbol == "missing");
  CHECK(result.errors[1].code == BindingErrorCode::server_owned_write);
  CHECK(result.errors[1].node_id == "searchBox");
  CHECK(result.errors[1].field == BindingField::bind_two_way);
  CHECK(result.errors[1].symbol == "gold");
  CHECK(result.errors[2].code == BindingErrorCode::missing_symbol);
  CHECK(result.errors[2].node_id == "shopPanel");
  CHECK(result.errors[2].field == BindingField::visible);
  CHECK(result.errors[2].symbol == "nope");  // reported once for the expression

  // Reading a ServerOwned field stays legal.
  doc.root.children[0].bind = "gold";
  const BindingResult read_only = resolve_bindings(doc, symbols);
  CHECK(read_only.errors.size() == 2);
}

void test_rename_breaks_build() {
  const MuteSymbols symbols = make_symbols();
  const UiDocument doc = make_document();

  const BindingResult before = resolve_bindings(doc, symbols);
  CHECK(before.ok());

  // The Mute author renames `score` to `points`: the same document no longer
  // compiles, and the error names the node, field and old symbol.
  MuteSymbols renamed = symbols;
  renamed.state[0].name = "points";
  const BindingResult after = resolve_bindings(doc, renamed);
  CHECK(!after.ok());
  CHECK(after.errors.size() == 2);  // title.bind and the visible expression
  CHECK(after.errors[0].code == BindingErrorCode::missing_symbol);
  CHECK(after.errors[0].node_id == "title");
  CHECK(after.errors[0].symbol == "score");
  CHECK(after.errors[1].symbol == "score");

  // Updating the document to the new name compiles again and points at the
  // same symbol by index.
  UiDocument fixed = doc;
  fixed.root.children[0].bind = "points";
  fixed.root.children[3].visible = "gold > 0 and points < 10";
  const BindingResult rebuilt = resolve_bindings(fixed, renamed);
  CHECK(rebuilt.ok());
  CHECK(rebuilt.bindings.size() == before.bindings.size());
  CHECK(rebuilt.bindings[0].symbol_index == 0);
}

}  // namespace

int main() {
  test_symbol_table();
  test_resolve_all_fields();
  test_errors();
  test_rename_breaks_build();
  if (failures == 0) std::printf("ui_binding_test: all checks passed\n");
  return failures == 0 ? 0 : 1;
}
