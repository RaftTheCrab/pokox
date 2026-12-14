#pragma once

#include "poko/render/ui_font_atlas.hpp"
#include "poko/studio/ui_document.hpp"
#include "poko/studio/ui_layout.hpp"
#include "poko/studio/ui_theme.hpp"

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

struct SDL_Renderer;
struct SDL_Texture;

namespace poko::render {

// PKUI -> SDL_RenderGeometry. The tessellator turns a laid-out document into a
// flat list of coloured and glyph quads; nothing here touches SDL, so the
// geometry is testable headlessly. `draw_ui_list` is the only SDL entry point
// and batches runs of quads that share a texture.
struct UiColor {
  std::uint8_t r = 255;
  std::uint8_t g = 255;
  std::uint8_t b = 255;
  std::uint8_t a = 255;

  [[nodiscard]] bool operator==(const UiColor&) const = default;
};

struct UiQuad {
  float x0 = 0.0f;
  float y0 = 0.0f;
  float x1 = 0.0f;
  float y1 = 0.0f;
  float u0 = 0.0f;
  float v0 = 0.0f;
  float u1 = 0.0f;
  float v1 = 0.0f;
  UiColor color{};
  bool textured = false;  // true: sample the font atlas
  bool strong = false;    // textured in the semibold face rather than regular
};

struct UiDrawList {
  std::vector<UiQuad> quads;

  void clear() { quads.clear(); }
  void solid(float x0, float y0, float x1, float y1, UiColor color);
  void glyph(float x0, float y0, float x1, float y1, float u0, float v0, float u1, float v1,
             UiColor color, bool strong = false);
  [[nodiscard]] std::size_t textured_quads() const;
  [[nodiscard]] std::size_t solid_quads() const;
  // FNV-1a 64 over the ordered quads: screenshots and tests compare this
  // instead of float noise.
  [[nodiscard]] std::uint64_t mesh_hash() const;
};

// Everything the tessellator reads. `text` and `ratio` override a node by id;
// the screen manager fills them from the save file and the match state.
struct UiRenderInputs {
  const studio::LayoutResult& layout;
  const studio::Theme& theme;
  const FontAtlas& regular;
  const FontAtlas& strong;
  std::map<std::string, std::string> text;
  std::map<std::string, float> ratio;
  std::string focused_id;
  std::string hovered_id;
};

// Token names shared with PkuiPass (`resolve_palette` reads the same keys), so
// the RHI compositor and the SDL backend can never disagree on a skin.
inline constexpr std::string_view kTokenPanel = "color.panel";
inline constexpr std::string_view kTokenPanelEdge = "color.bevel.dark";
inline constexpr std::string_view kTokenText = "color.text";
inline constexpr std::string_view kTokenTextDim = "color.text.disabled";
inline constexpr std::string_view kTokenAccent = "color.accent";
inline constexpr std::string_view kTokenAccentText = "color.accent.text";
inline constexpr std::string_view kTokenButton = "color.panel";
inline constexpr std::string_view kTokenButtonHover = "color.button.hover";
inline constexpr std::string_view kTokenButtonEdge = "color.bevel.light";
inline constexpr std::string_view kTokenTrack = "color.track";
inline constexpr std::string_view kTokenOk = "color.ok";
inline constexpr std::string_view kTokenDanger = "color.danger";
inline constexpr std::string_view kTokenGold = "color.gold";

void tessellate_ui(const UiRenderInputs& inputs, UiDrawList* out);

// Pure geometry, public for the renderer test: a nine-slice maps a source
// image's corners onto a target box; border cells never exceed half the box,
// so a box smaller than its borders still yields cells that sum to the box.
void nine_slice_quads(double x, double y, double w, double h,
                      const studio::NineSlice& slice, int image_width, int image_height,
                      UiColor tint, std::vector<UiQuad>* out);

// Classic bevel: top/left light, bottom/right dark, inner fill. Five quads.
void bevel_quads(double x, double y, double w, double h, double depth, UiColor light,
                 UiColor base, UiColor dark, std::vector<UiQuad>* out);

// Uploads the R8 coverage atlas as a white ARGB8888 texture whose alpha is the
// coverage. Returns false with a message when SDL rejects the texture.
[[nodiscard]] bool create_font_texture(SDL_Renderer* renderer, const FontAtlas& atlas,
                                       SDL_Texture** out_texture, std::string* out_error);

// Draws the list in order, batching consecutive quads that share a texture.
// `strong_texture` may be null when no semibold text is drawn.
void draw_ui_list(SDL_Renderer* renderer, SDL_Texture* regular_texture,
                  SDL_Texture* strong_texture, const UiDrawList& list);

}  // namespace poko::render
