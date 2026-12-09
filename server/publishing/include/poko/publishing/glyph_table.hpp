// VER-01: public glyph table v1. Tokens are opaque display identifiers;
// callers must never parse them as numbers or use them for authentication.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::publishing {

inline constexpr std::uint32_t kGlyphSeedV1 = 0x504F4B4Fu;
inline constexpr std::uint8_t kGlyphTableVersion = 1;

struct Utf8Symbol {
  std::uint32_t code_point{0};
  std::string bytes;
};

// Strict UTF-8 decode into Unicode scalar values. Overlong encodings,
// surrogates and values above U+10FFFF are rejected.
[[nodiscard]] std::optional<std::vector<Utf8Symbol>> split_utf8_symbols(
    std::string_view text);

// Reference xxHash32 used by the public glyph-table generator.
[[nodiscard]] std::uint32_t glyph_xxhash32(std::string_view bytes,
                                           std::uint32_t seed = kGlyphSeedV1);

// One v1 token for exactly one UTF-8 symbol. U and P are pinned to the values
// in docs/plan/08; malformed input or multiple symbols returns nullopt.
[[nodiscard]] std::optional<std::string> glyph_token_v1(std::string_view symbol);

// 0x01 || token(S1) || 0x1F || token(S2) ... . Empty or malformed input
// returns nullopt. The bytes are shared by Studio and the publishing Worker.
[[nodiscard]] std::optional<std::vector<std::uint8_t>> canonical_glyph_bytes_v1(
    std::string_view word);

}  // namespace poko::publishing
