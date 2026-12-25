// AST-05: deterministic PokoFont SDF atlas with glyph subsetting (spec 15
// "Fonts and text").
//
// A shipping PokoFont is an SDF atlas plus metrics. It is not the original
// TTF/OTF: Studio extracts only the glyphs that the game actually references
// from UI strings and Mute literals, rasterises each one into a fixed SDF
// cell, then packs those cells into one or more atlas pages. The runtime gets
// crisp scalable text without carrying a whole CJK font.
//
// This module owns the deterministic parts of that conversion:
//   - collect Unicode scalar values from UTF-8 UI and Mute text
//   - sort and deduplicate them (source order cannot change the output)
//   - verify that the source face covers every requested glyph
//   - pack fixed SDF cells in codepoint order into deterministic pages
//   - emit canonical plan bytes/fingerprint for CID generation
//
// It deliberately does NOT parse TTF/OTF outlines or rasterise distance
// fields. That must be done by a pinned font library so compiler/OS versions
// cannot perturb glyph pixels. The rasteriser consumes this plan and writes
// pixels into the assigned rectangles; subsetting and packing stay stable.
//
// AST-05 acceptance: a large CJK-capable face supplied with a UI that uses a
// handful of CJK characters produces a subset containing exactly those
// characters (plus the mandatory tofu), never the face's whole CJK range.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::resource {

inline constexpr std::uint32_t kSdfCellSize = 64;
inline constexpr std::uint32_t kSdfAtlasSize = 1024;
inline constexpr std::size_t kMaxFontGlyphs = 65536;  // spec 15 limit
inline constexpr char32_t kTofuCodepoint = U'\u25A1'; // visible white square
inline constexpr std::uint32_t kSdfCellsPerRow = kSdfAtlasSize / kSdfCellSize;
inline constexpr std::uint32_t kSdfCellsPerPage = kSdfCellsPerRow * kSdfCellsPerRow;

enum class FontError : std::uint8_t {
  none,
  empty_source_font,
  invalid_utf8,
  invalid_codepoint,
  missing_glyph,
  too_many_glyphs,
  empty_subset,
};

[[nodiscard]] inline const char* font_error_name(FontError error) {
  switch (error) {
    case FontError::none: return "none";
    case FontError::empty_source_font: return "empty_source_font";
    case FontError::invalid_utf8: return "invalid_utf8";
    case FontError::invalid_codepoint: return "invalid_codepoint";
    case FontError::missing_glyph: return "missing_glyph";
    case FontError::too_many_glyphs: return "too_many_glyphs";
    case FontError::empty_subset: return "empty_subset";
  }
  return "unknown";
}

struct UnicodeRange {
  char32_t first = 0;
  char32_t last = 0;  // inclusive

  [[nodiscard]] bool operator==(const UnicodeRange&) const = default;
};

struct FontSource {
  std::string source_hash;            // digest of source TTF/OTF bytes
  std::vector<UnicodeRange> coverage; // what the source face can rasterise
};

struct FontTextInput {
  std::vector<std::string> ui_strings;
  std::vector<std::string> mute_literals;
};

struct GlyphSlot {
  char32_t codepoint = 0;
  std::uint32_t page = 0;
  std::uint16_t x = 0;
  std::uint16_t y = 0;
  std::uint16_t width = static_cast<std::uint16_t>(kSdfCellSize);
  std::uint16_t height = static_cast<std::uint16_t>(kSdfCellSize);
  // Canonical metrics. A real rasteriser replaces bearing/advance with
  // values from the pinned font, but the units stay 1/64 em.
  std::int32_t advance_64 = 64;
  std::int32_t bearing_x_64 = 0;
  std::int32_t bearing_y_64 = 64;

  [[nodiscard]] bool operator==(const GlyphSlot&) const = default;
};

struct SdfFontPlan {
  std::vector<char32_t> glyphs;     // sorted, unique, includes tofu
  std::vector<GlyphSlot> slots;     // same order as glyphs
  std::uint32_t page_count = 0;
  std::string fingerprint;          // canonical plan text, stable across runs
  FontError error = FontError::none;
  char32_t problem_codepoint = 0;   // for missing/invalid errors

  [[nodiscard]] bool ok() const { return error == FontError::none; }
};

namespace font_detail {

[[nodiscard]] inline bool is_scalar(char32_t cp) {
  const std::uint32_t value = static_cast<std::uint32_t>(cp);
  return value <= 0x10ffffu && !(value >= 0xd800u && value <= 0xdfffu);
}

[[nodiscard]] inline bool covered(const FontSource& source, char32_t cp) {
  for (const UnicodeRange& range : source.coverage) {
    if (range.first <= cp && cp <= range.last) return true;
  }
  return false;
}

inline void append_uint(std::string& out, std::uint64_t value) {
  char buffer[21];
  std::size_t length = 0;
  if (value == 0) buffer[length++] = '0';
  while (value > 0 && length < sizeof(buffer)) {
    buffer[length++] = static_cast<char>('0' + value % 10);
    value /= 10;
  }
  while (length > 0) out.push_back(buffer[--length]);
}

inline void append_hex(std::string& out, std::uint32_t value) {
  static constexpr char digits[] = "0123456789ABCDEF";
  char buffer[8];
  std::size_t length = 0;
  do {
    buffer[length++] = digits[value & 0xfu];
    value >>= 4;
  } while (value != 0 && length < sizeof(buffer));
  while (length < 4) buffer[length++] = '0';
  while (length > 0) out.push_back(buffer[--length]);
}

// Strict UTF-8. Overlong forms, surrogates and values above U+10FFFF fail.
[[nodiscard]] inline bool decode_utf8(std::string_view text, std::vector<char32_t>& out,
                                      char32_t& problem) {
  std::size_t i = 0;
  while (i < text.size()) {
    const auto lead = static_cast<std::uint8_t>(text[i]);
    std::uint32_t value = 0;
    std::size_t count = 0;
    std::uint32_t minimum = 0;
    if (lead <= 0x7f) {
      value = lead; count = 1; minimum = 0;
    } else if ((lead & 0xe0u) == 0xc0u) {
      value = lead & 0x1fu; count = 2; minimum = 0x80;
    } else if ((lead & 0xf0u) == 0xe0u) {
      value = lead & 0x0fu; count = 3; minimum = 0x800;
    } else if ((lead & 0xf8u) == 0xf0u) {
      value = lead & 0x07u; count = 4; minimum = 0x10000;
    } else {
      problem = static_cast<char32_t>(lead);
      return false;
    }
    if (i + count > text.size()) {
      problem = static_cast<char32_t>(lead);
      return false;
    }
    for (std::size_t j = 1; j < count; ++j) {
      const auto byte = static_cast<std::uint8_t>(text[i + j]);
      if ((byte & 0xc0u) != 0x80u) {
        problem = static_cast<char32_t>(byte);
        return false;
      }
      value = (value << 6) | (byte & 0x3fu);
    }
    if (value < minimum || value > 0x10ffffu ||
        (value >= 0xd800u && value <= 0xdfffu)) {
      problem = static_cast<char32_t>(value);
      return false;
    }
    out.push_back(static_cast<char32_t>(value));
    i += count;
  }
  return true;
}

}  // namespace font_detail

// Number of glyphs the source face advertises across its ranges. Saturates
// at size_t max for malformed/overlapping giant declarations; used only for
// the subset-ratio diagnostic and acceptance test.
[[nodiscard]] inline std::size_t advertised_glyph_count(const FontSource& source) {
  std::size_t total = 0;
  for (const UnicodeRange& range : source.coverage) {
    if (!font_detail::is_scalar(range.first) || !font_detail::is_scalar(range.last) ||
        range.first > range.last) continue;
    const std::uint64_t count = static_cast<std::uint64_t>(range.last) -
                                static_cast<std::uint64_t>(range.first) + 1;
    if (count > std::numeric_limits<std::size_t>::max() - total) {
      return std::numeric_limits<std::size_t>::max();
    }
    total += static_cast<std::size_t>(count);
  }
  return total;
}

// Builds the subset and deterministic atlas assignment. Whitespace is kept:
// it has metrics even when its SDF cell is blank. The mandatory tofu glyph
// is always included so the runtime has a visible last resort.
[[nodiscard]] inline SdfFontPlan build_sdf_font_plan(const FontSource& source,
                                                     const FontTextInput& input) {
  SdfFontPlan plan;
  if (source.source_hash.empty()) {
    plan.error = FontError::empty_source_font;
    return plan;
  }

  std::vector<char32_t> collected;
  char32_t problem = 0;
  for (const std::string& text : input.ui_strings) {
    if (!font_detail::decode_utf8(text, collected, problem)) {
      plan.error = FontError::invalid_utf8;
      plan.problem_codepoint = problem;
      return plan;
    }
  }
  for (const std::string& text : input.mute_literals) {
    if (!font_detail::decode_utf8(text, collected, problem)) {
      plan.error = FontError::invalid_utf8;
      plan.problem_codepoint = problem;
      return plan;
    }
  }
  collected.push_back(kTofuCodepoint);
  std::sort(collected.begin(), collected.end());
  collected.erase(std::unique(collected.begin(), collected.end()), collected.end());
  if (collected.empty()) {
    plan.error = FontError::empty_subset;
    return plan;
  }
  if (collected.size() > kMaxFontGlyphs) {
    plan.error = FontError::too_many_glyphs;
    return plan;
  }
  for (const char32_t cp : collected) {
    if (!font_detail::is_scalar(cp)) {
      plan.error = FontError::invalid_codepoint;
      plan.problem_codepoint = cp;
      return plan;
    }
    if (!font_detail::covered(source, cp)) {
      plan.error = FontError::missing_glyph;
      plan.problem_codepoint = cp;
      return plan;
    }
  }

  plan.glyphs = collected;
  plan.slots.reserve(plan.glyphs.size());
  for (std::size_t index = 0; index < plan.glyphs.size(); ++index) {
    const std::uint32_t cell = static_cast<std::uint32_t>(index % kSdfCellsPerPage);
    GlyphSlot slot;
    slot.codepoint = plan.glyphs[index];
    slot.page = static_cast<std::uint32_t>(index / kSdfCellsPerPage);
    slot.x = static_cast<std::uint16_t>((cell % kSdfCellsPerRow) * kSdfCellSize);
    slot.y = static_cast<std::uint16_t>((cell / kSdfCellsPerRow) * kSdfCellSize);
    plan.slots.push_back(slot);
  }
  plan.page_count = static_cast<std::uint32_t>(
      (plan.glyphs.size() + kSdfCellsPerPage - 1) / kSdfCellsPerPage);

  // Canonical plan text. A rasteriser includes its pinned version and the
  // final atlas bytes in the real CID; this fingerprint pins the subset and
  // packing independent of those pixels.
  std::string fingerprint = "pokofont1:source=";
  fingerprint.append(source.source_hash);
  fingerprint.append(":cell=");
  font_detail::append_uint(fingerprint, kSdfCellSize);
  fingerprint.append(":atlas=");
  font_detail::append_uint(fingerprint, kSdfAtlasSize);
  fingerprint.append(":glyphs=");
  for (std::size_t i = 0; i < plan.glyphs.size(); ++i) {
    if (i != 0) fingerprint.push_back(',');
    font_detail::append_hex(fingerprint, static_cast<std::uint32_t>(plan.glyphs[i]));
  }
  plan.fingerprint = std::move(fingerprint);
  return plan;
}

[[nodiscard]] inline bool contains_glyph(const SdfFontPlan& plan, char32_t codepoint) {
  return std::binary_search(plan.glyphs.begin(), plan.glyphs.end(), codepoint);
}

}  // namespace poko::resource
