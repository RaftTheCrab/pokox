#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::render {

// AST-05: one TrueType face rasterized once into a deterministic R8 coverage
// atlas. The atlas is a pure function of the font bytes, the pixel height and
// the shipped codepoint set, so two runs — and two machines — hash the same
// bytes. Glyphs sit on integer cells packed in codepoint order; no floating
// point placement leaks into the packing.
struct FontGlyph {
  std::uint32_t codepoint = 0;
  int offset_x = 0;  // bitmap left edge relative to the pen, pixels
  int offset_y = 0;  // bitmap top edge relative to the baseline, y down
  int width = 0;
  int height = 0;
  float advance = 0.0f;
  float u0 = 0.0f;
  float v0 = 0.0f;
  float u1 = 0.0f;
  float v1 = 0.0f;
};

struct FontMetrics {
  float pixel_height = 0.0f;
  float ascent = 0.0f;   // pixels above the baseline
  float descent = 0.0f;  // pixels below the baseline, positive
  float line_gap = 0.0f;
  int line_height = 0;   // ceil(ascent + descent + line_gap)
  int atlas_width = 0;
  int atlas_height = 0;
};

class FontAtlas {
 public:
  // Rasterizes an in-memory TTF at `pixel_height`. Fails with a message when
  // the bytes are not a face stb_truetype accepts or the requested size has no
  // usable metrics; a failed load never produces a partial atlas.
  [[nodiscard]] static std::optional<FontAtlas> load(std::span<const std::uint8_t> ttf,
                                                     float pixel_height,
                                                     std::string* out_error = nullptr);

  [[nodiscard]] const FontGlyph* find(std::uint32_t codepoint) const noexcept;
  // Advance sum for a UTF-8 run; unknown codepoints advance by zero.
  [[nodiscard]] float measure(std::string_view utf8) const noexcept;
  [[nodiscard]] const FontMetrics& metrics() const noexcept { return metrics_; }
  [[nodiscard]] const std::vector<std::uint8_t>& coverage() const noexcept { return pixels_; }
  // FNV-1a 64 over the atlas pixels and metrics: the determinism check.
  [[nodiscard]] std::uint64_t content_hash() const noexcept { return hash_; }

 private:
  FontMetrics metrics_{};
  std::vector<FontGlyph> glyphs_;  // ascending codepoint
  std::vector<std::uint8_t> pixels_;
  std::uint64_t hash_ = 0;
};

}  // namespace poko::render
