#include "poko/assetpack/font_rasterizer.hpp"

#include "msdfgen.h"
#include "msdfgen-ext.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>

namespace poko::assetpack {
namespace {

bool set_error(std::string* error, const char* msg) noexcept {
  if (error) {
    try {
      *error = msg;
    } catch (...) {
      error->clear();
    }
  }
  return false;
}

std::uint8_t float_to_u8(float v) noexcept {
  const float clamped = std::clamp(v, 0.0f, 1.0f);
  return static_cast<std::uint8_t>(std::lround(clamped * 255.0f));
}

}  // namespace

bool rasterize_sdf_font(std::span<const std::uint8_t> ttf_bytes,
                        const resource::SdfFontPlan& plan,
                        RasterizedSdfFont& out,
                        std::string* error) noexcept {
  if (error) error->clear();
  out = RasterizedSdfFont{};

  if (!plan.ok()) {
    return set_error(error, resource::font_error_name(plan.error));
  }
  if (ttf_bytes.empty() || plan.slots.empty()) {
    return set_error(error, "empty font bytes or empty glyph plan");
  }

  try {
    std::unique_ptr<msdfgen::FreetypeHandle, void (*)(msdfgen::FreetypeHandle*)> ft(
        msdfgen::initializeFreetype(), &msdfgen::deinitializeFreetype);
    if (!ft) {
      return set_error(error, "initializeFreetype failed");
    }

    std::unique_ptr<msdfgen::FontHandle, void (*)(msdfgen::FontHandle*)> font(
        msdfgen::loadFontData(ft.get(), ttf_bytes.data(), static_cast<int>(ttf_bytes.size())),
        &msdfgen::destroyFont);
    if (!font) {
      return set_error(error, "loadFontData failed (invalid TTF/OTF)");
    }

    msdfgen::FontMetrics metrics{};
    if (!msdfgen::getFontMetrics(metrics, font.get(), msdfgen::FONT_SCALING_EM_NORMALIZED)) {
      return set_error(error, "getFontMetrics failed");
    }
    out.ascender_em = metrics.ascenderY;
    out.descender_em = metrics.descenderY;
    out.line_height_em = metrics.lineHeight;

    out.pages.resize(plan.page_count);
    for (auto& page : out.pages) {
      page.width = resource::kSdfAtlasSize;
      page.height = resource::kSdfAtlasSize;
      page.rgba8.assign(
          static_cast<std::size_t>(page.width) * static_cast<std::size_t>(page.height) * 4u, 0);
    }

    out.slots = plan.slots;
    const std::uint32_t cell = resource::kSdfCellSize;
    constexpr double kPxRange = 4.0;
    constexpr double kPadding = 4.0;

    msdfgen::Bitmap<float, 3> cell_bitmap(static_cast<int>(cell), static_cast<int>(cell));

    for (auto& slot : out.slots) {
      if (slot.page >= out.pages.size()) {
        return set_error(error, "glyph slot page out of range");
      }

      msdfgen::Shape shape;
      double advance_em = 0.0;
      const msdfgen::unicode_t cp = static_cast<msdfgen::unicode_t>(slot.codepoint);
      if (!msdfgen::loadGlyph(shape, font.get(), cp, msdfgen::FONT_SCALING_EM_NORMALIZED,
                              &advance_em)) {
        // If a glyph is missing in this face, keep a blank cell and fallback advance.
        continue;
      }

      slot.advance_64 = static_cast<std::int32_t>(std::lround(advance_em * 64.0));

      shape.normalize();
      if (!shape.contours.empty()) {
        msdfgen::edgeColoringSimple(shape, 3.0);
        const msdfgen::Shape::Bounds bounds = shape.getBounds();
        const double bw = std::max(1e-4, bounds.r - bounds.l);
        const double bh = std::max(1e-4, bounds.t - bounds.b);
        const double avail = static_cast<double>(cell) - 2.0 * kPadding;
        const double scale = std::min(avail / bw, avail / bh);

        const double tx = (static_cast<double>(cell) - bw * scale) * 0.5 / scale - bounds.l;
        const double ty = (static_cast<double>(cell) - bh * scale) * 0.5 / scale - bounds.b;

        slot.bearing_x_64 = static_cast<std::int32_t>(std::lround(bounds.l * 64.0));
        slot.bearing_y_64 = static_cast<std::int32_t>(std::lround(bounds.t * 64.0));

        const msdfgen::SDFTransformation xform(
            msdfgen::Projection(msdfgen::Vector2(scale, scale), msdfgen::Vector2(tx, ty)),
            msdfgen::Range(kPxRange / scale));
        msdfgen::generateMSDF(cell_bitmap, shape, xform);

        auto& page_rgba = out.pages[slot.page].rgba8;
        const std::uint32_t stride = out.pages[slot.page].width;
        for (std::uint32_t cy = 0; cy < cell; ++cy) {
          for (std::uint32_t cx = 0; cx < cell; ++cx) {
            const float* rgb = cell_bitmap(static_cast<int>(cx), static_cast<int>(cy));
            const std::uint32_t ax = slot.x + cx;
            const std::uint32_t ay = slot.y + (cell - 1u - cy);  // flip Y to top-down
            const std::size_t idx =
                (static_cast<std::size_t>(ay) * stride + static_cast<std::size_t>(ax)) * 4u;
            page_rgba[idx + 0] = float_to_u8(rgb[0]);
            page_rgba[idx + 1] = float_to_u8(rgb[1]);
            page_rgba[idx + 2] = float_to_u8(rgb[2]);
            page_rgba[idx + 3] = 255u;
          }
        }
      }
    }

    return true;
  } catch (...) {
    out = RasterizedSdfFont{};
    return set_error(error, "unexpected exception during SDF font rasterization");
  }
}

}  // namespace poko::assetpack
