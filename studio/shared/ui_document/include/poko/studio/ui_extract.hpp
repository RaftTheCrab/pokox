#pragma once

#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_strings.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// LOC-02: extraction from markup and Mute. The catalog compiler needs the set
// of localizable keys a UI document and Mute source use, so it can demand that
// every one exists. A key is written `@segment.segment`: an `@` followed by one
// or more dot-separated segments of `[A-Za-z0-9_]`. A node's `text`, `bind` and
// `visible` are keys only when the whole value is exactly one key; a Mute
// double-quoted string literal is a key only when the whole literal is one key.
// Any trailing content makes the value a non-key rather than a hit. Braces in a
// Mute literal interpolate an expression, and string literals nested inside
// those braces have their keys extracted too. The extracted key drops the `@`
// so it matches a catalog entry. Documents are walked in pre-order and report
// the id of the node that used the key; Mute hits report the source path and
// the one-based line and column of the `@`, with columns counted in UTF-8
// characters rather than bytes. Each node contributes one hit per distinct key
// it uses, and the same key used by two nodes stays two hits. A bare `@`, a key
// ending in `.` or an empty segment is an `invalid_key` error; an unterminated
// string literal is `unterminated_string` and an unclosed block comment is
// `unterminated_comment`. Extraction continues past each error.

struct ExtractHit {
  std::string key;
  std::string node_id;
  std::string path;
  std::size_t line = 0;
  std::size_t column = 0;

  [[nodiscard]] bool operator==(const ExtractHit&) const = default;
};

struct ExtractError {
  std::string code;
  std::string detail;
  std::size_t line = 0;

  [[nodiscard]] bool operator==(const ExtractError&) const = default;
};

struct ExtractResult {
  std::vector<ExtractHit> hits;
  std::vector<ExtractError> errors;

  [[nodiscard]] bool ok() const { return errors.empty(); }
};

[[nodiscard]] ExtractResult extract_document_keys(const Node& root);
[[nodiscard]] ExtractResult extract_mute_keys(std::string_view source, std::string_view path);

// Sorted and deduplicated across all hits.
[[nodiscard]] std::vector<std::string> unique_keys(const ExtractResult& result);

// Sorted unique keys for which the catalog has no entry.
[[nodiscard]] std::vector<std::string> missing_keys(const ExtractResult& result,
                                                    const StringCatalog& catalog);

}  // namespace poko::studio
