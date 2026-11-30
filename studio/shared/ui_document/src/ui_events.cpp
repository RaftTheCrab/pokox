#include "poko/studio/ui_events.hpp"

namespace poko::studio {
namespace {

void resolve_node(EventResult& result, const HandlerSymbols& symbols, const Node& node) {
  for (const EventBinding& binding : node.events) {
    if (binding.handler.empty()) {
      result.errors.push_back(EventError{EventErrorCode::empty_handler, node.id, binding.event, {}});
      continue;
    }
    const std::optional<std::size_t> index = symbols.index_of(binding.handler);
    if (!index) {
      result.errors.push_back(
          EventError{EventErrorCode::missing_handler, node.id, binding.event, binding.handler});
      continue;
    }
    const HandlerSymbol& symbol = symbols.functions[*index];
    result.events.push_back(ResolvedEvent{node.id, binding.event, binding.handler, *index,
                                          symbol.line, symbol.column});
  }
  for (const Node& child : node.children) resolve_node(result, symbols, child);
}

}  // namespace

const HandlerSymbol* HandlerSymbols::find(std::string_view name) const {
  for (const HandlerSymbol& symbol : functions)
    if (symbol.name == name) return &symbol;
  return nullptr;
}

std::optional<std::size_t> HandlerSymbols::index_of(std::string_view name) const {
  for (std::size_t i = 0; i < functions.size(); ++i)
    if (functions[i].name == name) return i;
  return std::nullopt;
}

HandlerSymbols collect_handlers(const mute::DeclarationAst& ast) {
  HandlerSymbols symbols;
  for (const mute::DeclarationNode& node : ast.nodes())
    if (node.kind == mute::DeclarationKind::fn_decl)
      symbols.functions.push_back(HandlerSymbol{node.spelling, node.begin.line, node.begin.column});
  return symbols;
}

std::string_view name(EventErrorCode code) {
  switch (code) {
    case EventErrorCode::missing_handler: return "missing_handler";
    case EventErrorCode::empty_handler: return "empty_handler";
  }
  return "missing_handler";
}

EventResult resolve_events(const UiDocument& document, const HandlerSymbols& symbols) {
  EventResult result;
  resolve_node(result, symbols, document.root);
  if (!result.ok()) result.events.clear();
  return result;
}

}  // namespace poko::studio
