#pragma once

#include "poko/studio/ui_document.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace poko::studio {

// STU-09: compile a document once into the `.pkx` UI payload so the runtime
// never parses JSON. The blob is "PKUI", a u16 format version, node and string
// counts, a deduplicated string table, then the nodes in pre-order. Every
// integer is little-endian; a string field is a u32 table index plus a u32 byte
// length, and each node ends with its child count followed by its children.
// compile_document is deterministic: the same tree always produces the same
// bytes and the same FNV-1a 64 hash over those bytes. load_document validates
// the whole blob and reports the first fault in `BinaryError.offset` without
// producing a root.

struct BinaryError {
  std::string code;
  std::string message;
  std::size_t offset = 0;

  [[nodiscard]] bool operator==(const BinaryError&) const = default;
};

struct BinaryDocument {
  std::vector<std::uint8_t> bytes;
  std::uint64_t hash = 0;

  [[nodiscard]] bool operator==(const BinaryDocument&) const = default;
};

struct BinaryLoadResult {
  std::optional<Node> root;
  std::uint64_t hash = 0;
  std::optional<BinaryError> error;

  [[nodiscard]] bool ok() const { return root.has_value() && !error.has_value(); }
};

[[nodiscard]] BinaryDocument compile_document(const Node& root);
[[nodiscard]] BinaryLoadResult load_document(std::span<const std::uint8_t> bytes);

}  // namespace poko::studio
