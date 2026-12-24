#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace poko::studio {

// LOC-05: SDF font fallback. A character resolves through the chain in
// registration order - game font first, then platform font, then system font -
// and the first face whose inclusive range covers it wins. A chain holds at
// most three faces, the fallback depth the localization spec allows, and an
// empty chain is legal. Registration validates the whole face before appending
// it: the name must be non-empty and unique within the chain, and every range
// must satisfy start <= end <= U+10FFFF; a fourth face is rejected by the depth
// limit. A miss resolves no face and carries the warning "missing glyph U+XXXX"
// (uppercase hex, at least four digits) so the renderer draws a tofu box with
// the codepoint instead of blank text. Surrogates U+D800..U+DFFF and values
// above U+10FFFF are invalid input and are reported apart from a miss.
// `subset_required` is true when a codepoint resolves on the named fallback
// face and the game face does not cover it, so a Latin game that relies on the
// platform font for CJK bundles no CJK subset of its own.

struct CodepointRange {
  char32_t start = 0;
  char32_t end = 0;  // inclusive

  [[nodiscard]] bool operator==(const CodepointRange&) const = default;
};

struct FontFace {
  std::string name;
  std::vector<CodepointRange> coverage;  // inclusive ranges, any order
  bool sdf = false;

  [[nodiscard]] bool operator==(const FontFace&) const = default;

  [[nodiscard]] bool covers(char32_t codepoint) const;
};

struct FontRegistration {
  std::string code;  // empty on success, else invalid_name, invalid_range,
                     // duplicate_face or depth_limit
  std::string message;

  [[nodiscard]] bool ok() const { return code.empty(); }
  [[nodiscard]] bool operator==(const FontRegistration&) const = default;
};

struct GlyphResolution {
  std::optional<std::string> face;  // resolved face name
  char32_t codepoint = 0;
  std::string code;     // empty when resolved, else missing_glyph or invalid_codepoint
  std::string warning;  // "missing glyph U+XXXX" on a miss, empty otherwise

  [[nodiscard]] bool ok() const { return face.has_value(); }
  [[nodiscard]] bool operator==(const GlyphResolution&) const = default;
};

class FontChain {
 public:
  static constexpr std::size_t kMaxFallbackDepth = 3;

  // Validates and appends `face`; a rejection leaves the chain unchanged.
  [[nodiscard]] FontRegistration add_face(FontFace face);

  [[nodiscard]] std::size_t size() const { return faces_.size(); }
  [[nodiscard]] bool empty() const { return faces_.empty(); }
  [[nodiscard]] const std::vector<FontFace>& faces() const { return faces_; }
  [[nodiscard]] const FontFace* find(std::string_view name) const;

  // The first registered face, which is the game font; null when empty.
  [[nodiscard]] const FontFace* game_face() const;

  [[nodiscard]] GlyphResolution resolve(char32_t codepoint) const;

  // True when some codepoint resolves on `face_name` and the game face does
  // not cover it. False for an unknown face, an empty chain or an empty list.
  [[nodiscard]] bool subset_required(std::string_view face_name,
                                     const std::vector<char32_t>& codepoints) const;

 private:
  std::vector<FontFace> faces_;
};

}  // namespace poko::studio
