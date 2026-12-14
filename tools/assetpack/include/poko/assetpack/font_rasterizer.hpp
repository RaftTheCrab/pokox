#pragma once

#include "poko/resource/sdf_font.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace poko::assetpack {

// AST-05 Studio font rasteriser: turns a TTF/OTF font buffer + deterministic
// SdfFontPlan into RGBA8 multi-channel SDF atlas pages (1024x1024 per page,
// 64x64 cells) and populated GlyphSlot metrics (1/64 em).

struct SdfAtlasPage {
  std::uint32_t width = resource::kSdfAtlasSize;
  std::uint32_t height = resource::kSdfAtlasSize;
  std::vector<std::uint8_t> rgba8;  // width * height * 4
};

struct RasterizedSdfFont {
  std::vector<resource::GlyphSlot> slots;
  std::vector<SdfAtlasPage> pages;
  double ascender_em = 0.0;
  double descender_em = 0.0;
  double line_height_em = 1.0;
};

// Rasterizes every glyph in `plan` using FreeType + msdfgen.
// `ttf_bytes` must be a valid TTF/OTF file in memory.
[[nodiscard]] bool rasterize_sdf_font(std::span<const std::uint8_t> ttf_bytes,
                                      const resource::SdfFontPlan& plan,
                                      RasterizedSdfFont& out,
                                      std::string* error = nullptr) noexcept;

}  // namespace poko::assetpack
