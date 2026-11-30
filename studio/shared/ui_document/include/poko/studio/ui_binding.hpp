#pragma once

#include "poko/studio/ui_document.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// STU-05: state binding to Mute symbols. A `.ui.json` document names the
// `@state` fields it binds to (`bind`, `bindTwoWay`, `listSource`, `visible`)
// and this pass resolves every name to an index in the Mute state table, the
// form the compiler stores. A name that no longer exists is a compile error,
// which is what makes a Mute rename break the UI build.

enum class SymbolAuthority : std::uint8_t { client, server_owned };

struct StateSymbol {
  std::string name;
  std::string type;  // Mute type name, e.g. "i32" or "Array<Item>"
  SymbolAuthority authority = SymbolAuthority::client;

  [[nodiscard]] bool operator==(const StateSymbol&) const = default;
};

// The Mute `@state` surface the document compiles against. STU-05 keeps it a
// plain table so the maker and its tests do not depend on the Mute parser; the
// semantic layer fills the same table when the compiler runs.
struct MuteSymbols {
  std::vector<StateSymbol> state;

  [[nodiscard]] const StateSymbol* find(std::string_view name) const;
  [[nodiscard]] std::optional<std::size_t> index_of(std::string_view name) const;
};

enum class BindingField : std::uint8_t { bind, bind_two_way, list_source, visible };
[[nodiscard]] std::string_view binding_field_name(BindingField field);

enum class BindingErrorCode : std::uint8_t {
  missing_symbol,      // the document names a state field Mute no longer has
  server_owned_write,  // bindTwoWay targets a ServerOwned field
};

struct BindingError {
  BindingErrorCode code = BindingErrorCode::missing_symbol;
  std::string node_id;
  BindingField field = BindingField::bind;
  std::string symbol;
};

struct ResolvedBinding {
  std::string node_id;
  BindingField field = BindingField::bind;
  std::size_t symbol_index = 0;  // index into MuteSymbols::state
};

struct BindingResult {
  std::vector<ResolvedBinding> bindings;
  std::vector<BindingError> errors;

  [[nodiscard]] bool ok() const { return errors.empty(); }
};

// Walks the document in pre-order and resolves every non-empty binding. The
// `bind` and `listSource` fields read any state field; `bindTwoWay` rejects
// ServerOwned fields; `visible` expressions are scanned for identifiers and
// each one must resolve (true/false/and/or/not/nil are keywords, not names).
[[nodiscard]] BindingResult resolve_bindings(const UiDocument& document,
                                             const MuteSymbols& symbols);

}  // namespace poko::studio
