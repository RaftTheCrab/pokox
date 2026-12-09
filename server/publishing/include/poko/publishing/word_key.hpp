// VER-03: public WordKey derivation shared by Studio and the publishing Worker.
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace poko::publishing {

// HMAC-SHA256(game_salt, canonical)[0..16], encoded as 32 lowercase hex
// characters. Empty salt or canonical bytes are rejected.
[[nodiscard]] std::optional<std::string> word_key_from_canonical(
    std::span<const std::uint8_t> game_salt,
    std::span<const std::uint8_t> canonical);

// Builds canonical glyph-table-v1 bytes for `word` and derives the WordKey.
// Malformed/empty words and empty salt return nullopt.
[[nodiscard]] std::optional<std::string> derive_word_key_v1(
    std::span<const std::uint8_t> game_salt, std::string_view word);

}  // namespace poko::publishing
