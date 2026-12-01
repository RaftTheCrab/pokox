#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::studio {

// LOC-01: the string catalog compiler. A catalog is one entry per line:
// `key = text` for a single form, or `key = [category] text | [category] text`
// for a plural, where category is one of the CLDR categories zero, one, two,
// few, many, other. The compiler validates the whole file and returns no
// catalog when any entry is bad, so the runtime never loads a half-edited
// catalog: keys are unique, every plural declares `other`, every text is
// non-empty, and all forms of one entry use the same placeholders.

struct StringForm {
  std::string category;
  std::string text;

  [[nodiscard]] bool operator==(const StringForm&) const = default;
};

struct StringEntry {
  std::string key;
  std::vector<StringForm> forms;  // source order; a single form is stored as `other`

  [[nodiscard]] bool operator==(const StringEntry&) const = default;
};

struct CatalogError {
  std::string code;
  std::string key;
  std::size_t line = 0;  // one-based source line of the entry
  std::string message;

  [[nodiscard]] bool operator==(const CatalogError&) const = default;
};

struct StringCatalog {
  std::vector<StringEntry> entries;  // source order
  std::string locale;

  [[nodiscard]] const StringEntry* find(std::string_view key) const;
};

struct CompileResult {
  std::optional<StringCatalog> catalog;
  std::vector<CatalogError> errors;  // source order, at most one per entry

  [[nodiscard]] bool ok() const { return errors.empty() && catalog.has_value(); }
};

// Grammar: one entry per line, blank lines ignored; `key = text`, or a plural
// whose forms are `[category] text` separated by `|`. A value is plural when it
// starts with `[` or contains `|`, so a leading bracket always opens a form and
// `|` cannot appear in catalog text. Rejection codes, one per bad entry:
//   duplicate_key, empty_entry, bad_category, missing_other,
//   placeholder_mismatch, bad_placeholder.
[[nodiscard]] CompileResult compile_catalog(std::string_view source, std::string_view locale);

struct FormatResult {
  std::optional<std::string> text;
  std::string code;

  [[nodiscard]] bool ok() const { return text.has_value(); }
};

// Selection picks `one` at count 1 and `other` at every other count, except
// that a declared `zero` (0), `two` (2), `few` (3..10) or `many` (11+) wins on
// the absolute count, and `other` is used whenever the picked form is absent.
// A failure sets code to `unknown_key`, `missing_argument`, `bad_placeholder`
// or `missing_form`.
[[nodiscard]] FormatResult format_string(
    const StringCatalog& catalog, std::string_view key, std::int32_t count,
    const std::vector<std::pair<std::string, std::string>>& args);

}  // namespace poko::studio
