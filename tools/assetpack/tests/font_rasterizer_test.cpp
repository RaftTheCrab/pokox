#include "poko/assetpack/font_rasterizer.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)

std::vector<std::uint8_t> read_system_font() {
  const char* candidates[] = {
      "C:/Windows/Fonts/segoeui.ttf",
      "C:/Windows/Fonts/arial.ttf",
      "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
  };
  for (const char* path : candidates) {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) continue;
    const auto sz = in.tellg();
    if (sz <= 0) continue;
    in.seekg(0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(sz));
    if (in.read(reinterpret_cast<char*>(bytes.data()), sz)) {
      return bytes;
    }
  }
  return {};
}
}  // namespace

int main() {
  using namespace poko::resource;
  using namespace poko::assetpack;

  FontSource face;
  face.source_hash = "test-face";
  face.coverage = {{U' ', U'~'}, {kTofuCodepoint, kTofuCodepoint}};

  FontTextInput input;
  input.ui_strings = {"Play PokoX!"};

  const SdfFontPlan plan = build_sdf_font_plan(face, input);
  CHECK(plan.ok());

  // 1. Fail-closed on invalid / empty TTF bytes.
  RasterizedSdfFont bad;
  std::string err;
  CHECK(!rasterize_sdf_font({}, plan, bad, &err));
  CHECK(!err.empty());
  const std::vector<std::uint8_t> garbage = {1, 2, 3, 4, 5, 6, 7, 8};
  CHECK(!rasterize_sdf_font(garbage, plan, bad, &err));
  CHECK(!err.empty());

  // 2. Real font rasterization + determinism check.
  const auto ttf = read_system_font();
  if (!ttf.empty()) {
    RasterizedSdfFont a, b;
    CHECK(rasterize_sdf_font(ttf, plan, a, &err));
    CHECK(err.empty());
    CHECK(rasterize_sdf_font(ttf, plan, b, &err));
    CHECK(a.pages.size() == 1);
    CHECK(a.pages[0].rgba8.size() == kSdfAtlasSize * kSdfAtlasSize * 4u);
    CHECK(a.pages[0].rgba8 == b.pages[0].rgba8);

    // Ensure non-trivial MSDF output was generated.
    std::size_t non_zero = 0;
    for (std::uint8_t byte : a.pages[0].rgba8) {
      if (byte != 0 && byte != 255) ++non_zero;
    }
    CHECK(non_zero > 100);
    CHECK(a.line_height_em > 0.0);
  } else {
    std::fprintf(stderr, "NOTE: no system TTF found; skipping live FreeType raster check\n");
  }

  return g_failures == 0 ? 0 : 1;
}
