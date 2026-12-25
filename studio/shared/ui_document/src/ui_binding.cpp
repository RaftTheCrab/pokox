#include "poko/studio/ui_binding.hpp"

#include <cctype>

namespace poko::studio {
namespace {

bool is_identifier_start(char c) {
  return std::isalpha(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool is_identifier_char(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) != 0 || c == '_';
}

bool is_keyword(std::string_view name) {
  return name == "true" || name == "false" || name == "and" || name == "or" || name == "not" ||
         name == "nil";
}

void resolve_name(BindingResult& result, const MuteSymbols& symbols, const std::string& node_id,
                  BindingField field, const std::string& name) {
  const std::optional<std::size_t> index = symbols.index_of(name);
  if (!index) {
    result.errors.push_back(BindingError{BindingErrorCode::missing_symbol, node_id, field, name});
    return;
  }
  if (field == BindingField::bind_two_way && symbols.state[*index].authority == SymbolAuthority::server_owned) {
    result.errors.push_back(
        BindingError{BindingErrorCode::server_owned_write, node_id, field, name});
    return;
  }
  result.bindings.push_back(ResolvedBinding{node_id, field, *index});
}

void resolve_visible(BindingResult& result, const MuteSymbols& symbols, const std::string& node_id,
                     const std::string& expression) {
  std::size_t i = 0;
  while (i < expression.size()) {
    if (!is_identifier_start(expression[i])) {
      ++i;
      continue;
    }
    const std::size_t start = i;
    while (i < expression.size() && is_identifier_char(expression[i])) ++i;
    const std::string name = expression.substr(start, i - start);
    if (is_keyword(name)) continue;
    // One error per unknown name per expression; repeats change nothing.
    bool reported = false;
    for (const BindingError& error : result.errors)
      if (error.code == BindingErrorCode::missing_symbol && error.node_id == node_id &&
          error.field == BindingField::visible && error.symbol == name)
        reported = true;
    if (!reported) resolve_name(result, symbols, node_id, BindingField::visible, name);
  }
}

void resolve_node(BindingResult& result, const MuteSymbols& symbols, const Node& node) {
  if (!node.bind.empty()) resolve_name(result, symbols, node.id, BindingField::bind, node.bind);
  if (!node.bind_two_way.empty())
    resolve_name(result, symbols, node.id, BindingField::bind_two_way, node.bind_two_way);
  if (!node.list_source.empty())
    resolve_name(result, symbols, node.id, BindingField::list_source, node.list_source);
  if (!node.visible.empty())
    resolve_visible(result, symbols, node.id, node.visible);
  for (const Node& child : node.children) resolve_node(result, symbols, child);
}

}  // namespace

const StateSymbol* MuteSymbols::find(std::string_view name) const {
  for (const StateSymbol& symbol : state)
    if (symbol.name == name) return &symbol;
  return nullptr;
}

std::optional<std::size_t> MuteSymbols::index_of(std::string_view name) const {
  for (std::size_t i = 0; i < state.size(); ++i)
    if (state[i].name == name) return i;
  return std::nullopt;
}

std::string_view binding_field_name(BindingField field) {
  switch (field) {
    case BindingField::bind: return "bind";
    case BindingField::bind_two_way: return "bindTwoWay";
    case BindingField::list_source: return "listSource";
    case BindingField::visible: return "visible";
  }
  return "bind";
}

BindingResult resolve_bindings(const UiDocument& document, const MuteSymbols& symbols) {
  BindingResult result;
  resolve_node(result, symbols, document.root);
  if (!result.ok()) result.bindings.clear();
  return result;
}

}  // namespace poko::studio
