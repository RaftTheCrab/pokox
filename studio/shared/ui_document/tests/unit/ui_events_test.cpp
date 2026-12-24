// STU-06: event wiring to Mute. Asserts that a node's `events[].handler`
// resolves to a `fn` declaration of a parsed Mute module, that the resolved
// entry keeps the declaration's source position (the maker's jump target) and
// that an unknown or empty handler is a typed error. Acceptance gate: clicking
// an event jumps to the function — the resolved line is the `fn` line.
#include "poko/studio/ui_events.hpp"

#include <cstdio>
#include <string>
#include <variant>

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

constexpr const char* kModule =
    "package \"shop\" version \"1\"\n"
    "\n"
    "fn on_click() -> i32 {\n"
    "  return 1;\n"
    "}\n"
    "\n"
    "fn on_close() -> i32 {\n"
    "  return 0;\n"
    "}\n";

HandlerSymbols parse_module_handlers() {
  const auto parsed = poko::mute::parse_declarations(kModule);
  const auto* ast = std::get_if<poko::mute::DeclarationAst>(&parsed);
  CHECK(ast != nullptr);
  if (ast == nullptr) return {};
  return collect_handlers(*ast);
}

Node node_with(const char* id) {
  Node node;
  node.id = id;
  return node;
}

Node button(const char* id, const char* event, const char* handler) {
  Node node = node_with(id);
  node.events.push_back(EventBinding{event, handler});
  return node;
}

void test_collect_handlers() {
  const HandlerSymbols symbols = parse_module_handlers();
  CHECK(symbols.functions.size() == 2);
  if (symbols.functions.size() != 2) return;

  CHECK(symbols.functions[0].name == "on_click");
  CHECK(symbols.functions[0].line == 3);
  CHECK(symbols.functions[0].column == 1);
  CHECK(symbols.functions[1].name == "on_close");
  CHECK(symbols.functions[1].line == 7);

  CHECK(symbols.find("on_close") != nullptr);
  CHECK(symbols.find("on_close")->line == 7);
  CHECK(symbols.find("nope") == nullptr);
  CHECK(symbols.index_of("on_click") == std::optional<std::size_t>{0});
  CHECK(symbols.index_of("nope") == std::nullopt);

  CHECK(name(EventErrorCode::missing_handler) == "missing_handler");
  CHECK(name(EventErrorCode::empty_handler) == "empty_handler");
}

void test_click_jumps_to_function() {
  const HandlerSymbols symbols = parse_module_handlers();

  UiDocument doc;
  doc.root = node_with("root");
  doc.root.children.push_back(button("buyButton", "onClick", "on_click"));
  doc.root.children.push_back(node_with("priceLabel"));

  const EventResult result = resolve_events(doc, symbols);
  CHECK(result.ok());
  CHECK(result.errors.empty());
  CHECK(result.events.size() == 1);
  if (result.events.size() != 1) return;

  // The click resolves to the function's declaration line: that is the jump.
  CHECK(result.events[0].node_id == "buyButton");
  CHECK(result.events[0].event == "onClick");
  CHECK(result.events[0].handler == "on_click");
  CHECK(result.events[0].function_index == 0);
  CHECK(result.events[0].line == 3);
  CHECK(result.events[0].column == 1);
  CHECK(result.events[0].line == symbols.functions[result.events[0].function_index].line);
}

void test_pre_order_and_multiple_events() {
  const HandlerSymbols symbols = parse_module_handlers();

  UiDocument doc;
  doc.root = button("panel", "onOpen", "on_close");
  Node row = node_with("row");
  row.children.push_back(button("rowButton", "onClick", "on_click"));
  row.children.push_back(button("rowClose", "onClick", "on_close"));
  doc.root.children.push_back(row);

  const EventResult result = resolve_events(doc, symbols);
  CHECK(result.ok());
  CHECK(result.events.size() == 3);
  if (result.events.size() != 3) return;

  CHECK(result.events[0].node_id == "panel");
  CHECK(result.events[0].event == "onOpen");
  CHECK(result.events[0].function_index == 1);
  CHECK(result.events[1].node_id == "rowButton");
  CHECK(result.events[1].function_index == 0);
  CHECK(result.events[2].node_id == "rowClose");
  CHECK(result.events[2].function_index == 1);
}

void test_errors() {
  const HandlerSymbols symbols = parse_module_handlers();

  UiDocument doc;
  doc.root = node_with("root");
  doc.root.children.push_back(button("buyButton", "onClick", "nope"));
  doc.root.children.push_back(button("nameField", "onChange", ""));
  doc.root.children.push_back(button("closeButton", "onClick", "on_close"));

  const EventResult result = resolve_events(doc, symbols);
  CHECK(!result.ok());
  CHECK(result.errors.size() == 2);
  // A failed resolve hands back no events, so a document is never half-wired.
  CHECK(result.events.empty());
  if (result.errors.size() != 2) return;

  CHECK(result.errors[0].code == EventErrorCode::missing_handler);
  CHECK(result.errors[0].node_id == "buyButton");
  CHECK(result.errors[0].event == "onClick");
  CHECK(result.errors[0].handler == "nope");
  CHECK(result.errors[1].code == EventErrorCode::empty_handler);
  CHECK(result.errors[1].node_id == "nameField");
  CHECK(result.errors[1].event == "onChange");
}

void test_duplicate_handler_names() {
  HandlerSymbols symbols;
  symbols.functions.push_back({"on_click", 3, 1});
  symbols.functions.push_back({"on_click", 9, 1});
  CHECK(symbols.index_of("on_click") == std::optional<std::size_t>{0});
}

}  // namespace

int main() {
  test_collect_handlers();
  test_click_jumps_to_function();
  test_pre_order_and_multiple_events();
  test_errors();
  test_duplicate_handler_names();
  if (failures != 0) {
    std::fprintf(stderr, "ui_events_test: %d check(s) failed\n", failures);
    return 1;
  }
  std::printf("ui_events_test: all checks passed\n");
  return 0;
}
