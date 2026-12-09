#include "poko/publishing/word_key.hpp"

#include "poko/net/frame.hpp"
#include "poko/publishing/glyph_table.hpp"

#include <vector>

namespace poko::publishing {
namespace {

std::string first_16_hex(const std::vector<std::uint8_t>& bytes) {
  static constexpr char kDigits[] = "0123456789abcdef";
  if (bytes.size() < 16) return {};
  std::string out;
  out.reserve(32);
  for (std::size_t i = 0; i < 16; ++i) {
    out.push_back(kDigits[bytes[i] >> 4]);
    out.push_back(kDigits[bytes[i] & 0x0Fu]);
  }
  return out;
}

}  // namespace

std::optional<std::string> word_key_from_canonical(
    std::span<const std::uint8_t> game_salt,
    std::span<const std::uint8_t> canonical) {
  if (game_salt.empty() || canonical.empty()) return std::nullopt;
  const std::vector<std::uint8_t> key(game_salt.begin(), game_salt.end());
  const auto digest = net::hmac_sha256(key, canonical.data(), canonical.size());
  const std::string word_key = first_16_hex(digest);
  if (word_key.size() != 32) return std::nullopt;
  return word_key;
}

std::optional<std::string> derive_word_key_v1(
    std::span<const std::uint8_t> game_salt, std::string_view word) {
  const auto canonical = canonical_glyph_bytes_v1(word);
  if (!canonical) return std::nullopt;
  return word_key_from_canonical(game_salt, *canonical);
}

}  // namespace poko::publishing
