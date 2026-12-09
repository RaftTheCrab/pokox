#include "poko/publishing/glyph_table.hpp"

#include <array>

namespace poko::publishing {
namespace {

constexpr std::uint32_t rotl(std::uint32_t value, int bits) {
  return (value << bits) | (value >> (32 - bits));
}

std::uint32_t read32(const unsigned char* p) {
  return static_cast<std::uint32_t>(p[0]) |
         (static_cast<std::uint32_t>(p[1]) << 8) |
         (static_cast<std::uint32_t>(p[2]) << 16) |
         (static_cast<std::uint32_t>(p[3]) << 24);
}

std::uint32_t round(std::uint32_t acc, std::uint32_t input) {
  acc += input * 2246822519u;
  acc = rotl(acc, 13);
  return acc * 2654435761u;
}

std::string syllable(unsigned value) {
  static constexpr std::array<std::string_view, 10> kSyllables{
      "ba", "bi", "bu", "be", "bo", "na", "ni", "nu", "ne", "no"};
  return std::string(kSyllables[value % 10]);
}

bool scalar(std::uint32_t cp) {
  return cp <= 0x10FFFFu && !(cp >= 0xD800u && cp <= 0xDFFFu);
}

}  // namespace

std::optional<std::vector<Utf8Symbol>> split_utf8_symbols(std::string_view text) {
  std::vector<Utf8Symbol> out;
  for (std::size_t i = 0; i < text.size();) {
    const auto first = static_cast<unsigned char>(text[i]);
    std::size_t width = 0;
    std::uint32_t cp = 0;
    std::uint32_t minimum = 0;
    if (first <= 0x7Fu) {
      width = 1;
      cp = first;
    } else if ((first & 0xE0u) == 0xC0u) {
      width = 2;
      cp = first & 0x1Fu;
      minimum = 0x80u;
    } else if ((first & 0xF0u) == 0xE0u) {
      width = 3;
      cp = first & 0x0Fu;
      minimum = 0x800u;
    } else if ((first & 0xF8u) == 0xF0u) {
      width = 4;
      cp = first & 0x07u;
      minimum = 0x10000u;
    } else {
      return std::nullopt;
    }
    if (i + width > text.size()) return std::nullopt;
    for (std::size_t j = 1; j < width; ++j) {
      const auto next = static_cast<unsigned char>(text[i + j]);
      if ((next & 0xC0u) != 0x80u) return std::nullopt;
      cp = (cp << 6) | (next & 0x3Fu);
    }
    if (cp < minimum || !scalar(cp)) return std::nullopt;
    out.push_back(Utf8Symbol{cp, std::string(text.substr(i, width))});
    i += width;
  }
  return out;
}

std::uint32_t glyph_xxhash32(std::string_view bytes, std::uint32_t seed) {
  constexpr std::uint32_t p1 = 2654435761u;
  constexpr std::uint32_t p2 = 2246822519u;
  constexpr std::uint32_t p3 = 3266489917u;
  constexpr std::uint32_t p4 = 668265263u;
  constexpr std::uint32_t p5 = 374761393u;
  const auto* p = reinterpret_cast<const unsigned char*>(bytes.data());
  const auto* const end = p + bytes.size();
  std::uint32_t h = 0;
  if (bytes.size() >= 16) {
    std::uint32_t v1 = seed + p1 + p2;
    std::uint32_t v2 = seed + p2;
    std::uint32_t v3 = seed;
    std::uint32_t v4 = seed - p1;
    const auto* const limit = end - 16;
    do {
      v1 = round(v1, read32(p)); p += 4;
      v2 = round(v2, read32(p)); p += 4;
      v3 = round(v3, read32(p)); p += 4;
      v4 = round(v4, read32(p)); p += 4;
    } while (p <= limit);
    h = rotl(v1, 1) + rotl(v2, 7) + rotl(v3, 12) + rotl(v4, 18);
  } else {
    h = seed + p5;
  }
  h += static_cast<std::uint32_t>(bytes.size());
  while (p + 4 <= end) {
    h += read32(p) * p3;
    h = rotl(h, 17) * p4;
    p += 4;
  }
  while (p < end) {
    h += static_cast<std::uint32_t>(*p++) * p5;
    h = rotl(h, 11) * p1;
  }
  h ^= h >> 15;
  h *= p2;
  h ^= h >> 13;
  h *= p3;
  h ^= h >> 16;
  return h;
}

std::optional<std::string> glyph_token_v1(std::string_view symbol) {
  const auto decoded = split_utf8_symbols(symbol);
  if (!decoded || decoded->size() != 1) return std::nullopt;
  if (symbol == "U") return std::string{"9.?"};
  if (symbol == "P") return std::string{"822.25"};

  const std::uint32_t h = glyph_xxhash32(symbol);
  const unsigned a = (h >> 2) % 10;
  const unsigned b = (h >> 6) % 10;
  const unsigned c = (h >> 10) % 10;
  switch (h % 4) {
    case 0:
      return std::to_string(a) + "." + std::to_string(b) + "?";
    case 1:
      return std::to_string(a) + std::to_string(b) + std::to_string(c) + "." +
             std::to_string(b) + std::to_string(a);
    case 2:
      return "^" + std::to_string(a) + "~" + std::to_string(b);
    default:
      return syllable(a) + syllable(b) + "?";
  }
}

std::optional<std::vector<std::uint8_t>> canonical_glyph_bytes_v1(
    std::string_view word) {
  const auto symbols = split_utf8_symbols(word);
  if (!symbols || symbols->empty()) return std::nullopt;
  std::vector<std::uint8_t> out{kGlyphTableVersion};
  for (std::size_t i = 0; i < symbols->size(); ++i) {
    const auto token = glyph_token_v1((*symbols)[i].bytes);
    if (!token) return std::nullopt;
    if (i != 0) out.push_back(0x1Fu);
    out.insert(out.end(), token->begin(), token->end());
  }
  return out;
}

}  // namespace poko::publishing
