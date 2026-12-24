#pragma once

#include "poko/mute/declaration.hpp"
#include "poko/studio/ui_document.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-06: event wiring to Mute. A `.ui.json` node names the Mute function that
// handles each of its events (`onClick`, ...). This pass resolves every
// `events[].handler` to a function of the module's declaration AST, keeping the
// declaration's source line and column so the maker can open the function when
// the handler is clicked.

struct HandlerSymbol {
  std::string name;
  std::size_t line = 0;    // one-based, from the declaration's `fn` token
  std::size_t column = 0;  // one-based Unicode-scalar column

  [[nodiscard]] bool operator==(const HandlerSymbol&) const = default;
};

struct HandlerSymbols {
  std::vector<HandlerSymbol> functions;  // in source order

  [[nodiscard]] const HandlerSymbol* find(std::string_view name) const;
  [[nodiscard]] std::optional<std::size_t> index_of(std::string_view name) const;
};

// Collects every `fn` declaration of the module in source order.
[[nodiscard]] HandlerSymbols collect_handlers(const mute::DeclarationAst& ast);

enum class EventErrorCode : std::uint8_t {
  missing_handler,  // the document names a function the module does not declare
  empty_handler,    // the event entry has no handler at all
};

struct EventError {
  EventErrorCode code = EventErrorCode::missing_handler;
  std::string node_id;
  std::string event;
  std::string handler;

  [[nodiscard]] bool operator==(const EventError&) const = default;
};

struct ResolvedEvent {
  std::string node_id;
  std::string event;
  std::string handler;
  std::size_t function_index = 0;  // index into HandlerSymbols::functions
  std::size_t line = 0;            // the jump target, copied from the symbol
  std::size_t column = 0;

  [[nodiscard]] bool operator==(const ResolvedEvent&) const = default;
};

struct EventResult {
  std::vector<ResolvedEvent> events;
  std::vector<EventError> errors;

  [[nodiscard]] bool ok() const { return errors.empty(); }
};

// Walks the document in pre-order and resolves every event binding. One error
// per unresolvable binding; a result with any error carries no events, so a
// caller cannot half-wire a document.
[[nodiscard]] EventResult resolve_events(const UiDocument& document,
                                         const HandlerSymbols& symbols);

[[nodiscard]] std::string_view name(EventErrorCode code);

}  // namespace poko::studio
