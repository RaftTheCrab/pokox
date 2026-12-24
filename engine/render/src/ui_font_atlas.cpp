#include "poko/render/ui_font_atlas.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"

namespace poko::render {
namespace {

constexpr int kAtlasWidth = 512;
constexpr int kAtlasPadding = 1;

std::vector<std::uint32_t> shipped_codepoints() {
  std::vector<std::uint32_t> points;
  for (std::uint32_t cp = 0x20; cp <= 0x7E; ++cp) points.push_back(cp);
  for (std::uint32_t cp = 0xA0; cp <= 0xFF; ++cp) points.push_back(cp);
  constexpr std::uint32_t kExtras[] = {
      0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2026, 0x20AC,
      0x2190, 0x2191, 0x2192, 0x2193, 0x2713, 0x25B2, 0x25BC,
  };
  points.insert(points.end(), std::begin(kExtras), std::end(kExtras));
  std::sort(points.begin(), points.end());
  points.erase(std::unique(points.begin(), points.end()), points.end());
  return points;
}

// UTF-8 decode: returns the codepoint and advances `index`. Invalid bytes are
// reported as U+FFFD so a broken string renders visible tofu, never a crash.
std::uint32_t decode_utf8(std::string_view text, std::size_t* index) {
  const auto lead = static_cast<unsigned char>(text[*index]);
  if (lead < 0x80) {
    ++*index;
    return lead;
  }
  int extra = 0;
  std::uint32_t value = 0;
  if ((lead & 0xE0) == 0xC0) {
    extra = 1;
    value = lead & 0x1F;
  } else if ((lead & 0xF0) == 0xE0) {
    extra = 2;
    value = lead & 0x0F;
  } else if ((lead & 0xF8) == 0xF0) {
    extra = 3;
    value = lead & 0x07;
  } else {
    ++*index;
    return 0xFFFD;
  }
  if (*index + static_cast<std::size_t>(extra) >= text.size()) {
    ++*index;
    return 0xFFFD;
  }
  for (int i = 1; i <= extra; ++i) {
    const auto byte = static_cast<unsigned char>(text[*index + i]);
    if ((byte & 0xC0) != 0x80) {
      ++*index;
      return 0xFFFD;
    }
    value = (value << 6) | (byte & 0x3F);
  }
  *index += static_cast<std::size_t>(extra) + 1;
  return value;
}

std::uint64_t fnv1a(std::uint64_t hash, const void* data, std::size_t size) {
  const auto* bytes = static_cast<const std::uint8_t*>(data);
  for (std::size_t i = 0; i < size; ++i) {
    hash ^= bytes[i];
    hash *= 1099511628211ull;
  }
  return hash;
}

}  // namespace

std::optional<FontAtlas> FontAtlas::load(std::span<const std::uint8_t> ttf,
                                         float pixel_height, std::string* out_error) {
  const auto fail = [out_error](const char* message) -> std::optional<FontAtlas> {
    if (out_error != nullptr) *out_error = message;
    return std::nullopt;
  };
  if (ttf.empty()) return fail("font bytes are empty");
  if (!(pixel_height >= 4.0f && pixel_height <= 256.0f)) {
    return fail("font pixel height must be within 4..256");
  }

  stbtt_fontinfo info{};
  const int offset = stbtt_GetFontOffsetForIndex(ttf.data(), 0);
  if (offset < 0 || !stbtt_InitFont(&info, ttf.data(), offset)) {
    return fail("unrecognized TrueType face");
  }
  const float scale = stbtt_ScaleForPixelHeight(&info, pixel_height);
  if (!(scale > 0.0f)) return fail("font has no usable scale");

  int ascent_raw = 0;
  int descent_raw = 0;
  int line_gap_raw = 0;
  stbtt_GetFontVMetrics(&info, &ascent_raw, &descent_raw, &line_gap_raw);

  FontAtlas atlas;
  atlas.metrics_.pixel_height = pixel_height;
  atlas.metrics_.ascent = static_cast<float>(ascent_raw) * scale;
  atlas.metrics_.descent = static_cast<float>(-descent_raw) * scale;
  atlas.metrics_.line_gap = static_cast<float>(line_gap_raw) * scale;
  atlas.metrics_.line_height =
      static_cast<int>(std::ceil(atlas.metrics_.ascent + atlas.metrics_.descent +
                                atlas.metrics_.line_gap));
  atlas.metrics_.atlas_width = kAtlasWidth;

  const std::vector<std::uint32_t> codepoints = shipped_codepoints();
  struct PendingGlyph {
    FontGlyph glyph;
    int cell_x = 0;
    int cell_y = 0;
  };
  std::vector<PendingGlyph> pending;
  pending.reserve(codepoints.size());

  int pen_x = kAtlasPadding;
  int pen_y = kAtlasPadding;
  int row_height = 0;
  for (const std::uint32_t codepoint : codepoints) {
    int advance_raw = 0;
    int left_bearing_raw = 0;
    stbtt_GetCodepointHMetrics(&info, codepoint, &advance_raw, &left_bearing_raw);
    int width = 0;
    int height = 0;
    int offset_x = 0;
    int offset_y = 0;
    unsigned char* bitmap =
        stbtt_GetCodepointBitmap(&info, scale, scale, codepoint, &width, &height, &offset_x,
                                 &offset_y);

    PendingGlyph glyph;
    glyph.glyph.codepoint = codepoint;
    glyph.glyph.advance = static_cast<float>(advance_raw) * scale;
    glyph.glyph.offset_x = offset_x;
    glyph.glyph.offset_y = offset_y;
    glyph.glyph.width = width;
    glyph.glyph.height = height;

    if (width > 0 && height > 0) {
      if (width + 2 * kAtlasPadding > kAtlasWidth) {
        stbtt_FreeBitmap(bitmap, nullptr);
        return fail("glyph wider than the atlas row");
      }
      if (pen_x + width + kAtlasPadding > kAtlasWidth) {
        pen_x = kAtlasPadding;
        pen_y += row_height + kAtlasPadding;
        row_height = 0;
      }
      glyph.cell_x = pen_x;
      glyph.cell_y = pen_y;
      pen_x += width + kAtlasPadding;
      row_height = std::max(row_height, height);
    }
    stbtt_FreeBitmap(bitmap, nullptr);
    pending.push_back(glyph);
  }

  const int atlas_height = pen_y + row_height + kAtlasPadding;
  atlas.metrics_.atlas_height = atlas_height;
  atlas.pixels_.assign(static_cast<std::size_t>(kAtlasWidth) *
                           static_cast<std::size_t>(atlas_height),
                       0);

  for (PendingGlyph& entry : pending) {
    FontGlyph& glyph = entry.glyph;
    if (glyph.width > 0 && glyph.height > 0) {
      int width = 0;
      int height = 0;
      int offset_x = 0;
      int offset_y = 0;
      unsigned char* bitmap = stbtt_GetCodepointBitmap(&info, scale, scale, glyph.codepoint,
                                                       &width, &height, &offset_x, &offset_y);
      if (bitmap != nullptr) {
        for (int row = 0; row < height; ++row) {
          std::memcpy(atlas.pixels_.data() +
                          static_cast<std::size_t>(entry.cell_y + row) * kAtlasWidth +
                          static_cast<std::size_t>(entry.cell_x),
                      bitmap + static_cast<std::size_t>(row) * width,
                      static_cast<std::size_t>(width));
        }
        stbtt_FreeBitmap(bitmap, nullptr);
      }
      glyph.u0 = static_cast<float>(entry.cell_x) / static_cast<float>(kAtlasWidth);
      glyph.v0 = static_cast<float>(entry.cell_y) / static_cast<float>(atlas_height);
      glyph.u1 = static_cast<float>(entry.cell_x + glyph.width) / static_cast<float>(kAtlasWidth);
      glyph.v1 = static_cast<float>(entry.cell_y + glyph.height) / static_cast<float>(atlas_height);
    }
    atlas.glyphs_.push_back(glyph);
  }

  std::uint64_t hash = 1469598103934665603ull;
  hash = fnv1a(hash, atlas.pixels_.data(), atlas.pixels_.size());
  hash = fnv1a(hash, &atlas.metrics_, sizeof(atlas.metrics_));
  atlas.hash_ = hash;
  return atlas;
}

const FontGlyph* FontAtlas::find(std::uint32_t codepoint) const noexcept {
  const auto it = std::lower_bound(glyphs_.begin(), glyphs_.end(), codepoint,
                                   [](const FontGlyph& glyph, std::uint32_t value) {
                                     return glyph.codepoint < value;
                                   });
  if (it == glyphs_.end() || it->codepoint != codepoint) return nullptr;
  return &*it;
}

float FontAtlas::measure(std::string_view utf8) const noexcept {
  float width = 0.0f;
  std::size_t index = 0;
  while (index < utf8.size()) {
    const std::uint32_t codepoint = decode_utf8(utf8, &index);
    if (const FontGlyph* glyph = find(codepoint); glyph != nullptr) width += glyph->advance;
  }
  return width;
}

}  // namespace poko::render
