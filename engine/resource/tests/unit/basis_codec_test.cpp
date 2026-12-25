#include "poko/assetpack/texture_encoder.hpp"
#include "poko/resource/asset_store.hpp"
#include "poko/resource/basis_codec.hpp"

#include <cstdint>
#include <cstdio>
#include <filesystem>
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

std::vector<std::uint8_t> make_checker_rgba(std::uint32_t w, std::uint32_t h) {
  std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4u, 0);
  for (std::uint32_t y = 0; y < h; ++y) {
    for (std::uint32_t x = 0; x < w; ++x) {
      const std::size_t i = (static_cast<std::size_t>(y) * w + x) * 4u;
      const bool odd = ((x / 8u) + (y / 8u)) % 2u != 0u;
      px[i + 0] = odd ? static_cast<std::uint8_t>(x * 4u) : 32u;
      px[i + 1] = odd ? 220u : static_cast<std::uint8_t>(y * 4u);
      px[i + 2] = odd ? 64u : 200u;
      px[i + 3] = 255u;
    }
  }
  return px;
}
}  // namespace

int main() {
  using namespace poko::resource;
  using namespace poko::assetpack;

  const auto rgba = make_checker_rgba(64, 64);

  // 1. Encode UASTC + Zstd KTX2 twice -> byte-identical deterministic output.
  TextureImportSettings uastc_cfg;
  uastc_cfg.mode = BasisMode::uastc;
  uastc_cfg.color_space = ColorSpace::srgb;
  uastc_cfg.mipmaps = true;

  std::vector<std::uint8_t> ktx2_a, ktx2_b;
  std::string err;
  CHECK(encode_ktx2_basis(rgba, 64, 64, uastc_cfg, ktx2_a, &err));
  CHECK(err.empty());
  CHECK(encode_ktx2_basis(rgba, 64, 64, uastc_cfg, ktx2_b, &err));
  CHECK(ktx2_a == ktx2_b);
  CHECK(ktx2_a.size() > 80);

  // 2. Transcode UASTC KTX2 into BC7, ASTC 4x4, ETC2, and RGBA8.
  for (TranscodeTarget target : {TranscodeTarget::bc7_rgba, TranscodeTarget::astc_4x4_rgba,
                                 TranscodeTarget::etc2_rgba, TranscodeTarget::rgba8_uncompressed}) {
    TranscodedTexture tex;
    CHECK(transcode_ktx2_basis(ktx2_a, target, tex, &err));
    CHECK(tex.width == 64 && tex.height == 64);
    CHECK(tex.is_srgb);
    CHECK(tex.mips.size() == 7);  // 64,32,16,8,4,2,1
    CHECK(!tex.mips[0].bytes.empty());
    CHECK(tex.mips[0].row_pitch_bytes > 0);
  }

  // 3. Encode ETC1S KTX2 and transcode to RGBA8.
  TextureImportSettings etc1s_cfg;
  etc1s_cfg.mode = BasisMode::etc1s;
  etc1s_cfg.color_space = ColorSpace::linear;
  etc1s_cfg.mipmaps = false;

  std::vector<std::uint8_t> etc1s_ktx2;
  CHECK(encode_ktx2_basis(rgba, 64, 64, etc1s_cfg, etc1s_ktx2, &err));
  TranscodedTexture etc1s_tex;
  CHECK(transcode_ktx2_basis(etc1s_ktx2, TranscodeTarget::rgba8_uncompressed, etc1s_tex, &err));
  CHECK(!etc1s_tex.is_srgb);
  CHECK(etc1s_tex.mips.size() == 1);
  if (!etc1s_tex.mips.empty()) {
    CHECK(etc1s_tex.mips[0].bytes.size() == 64u * 64u * 4u);
  }

  // 4. Fail-closed on empty / truncated input.
  TranscodedTexture bad;
  CHECK(!transcode_ktx2_basis({}, TranscodeTarget::rgba8_uncompressed, bad, &err));
  CHECK(!err.empty());
  std::vector<std::uint8_t> truncated(ktx2_a.begin(), ktx2_a.begin() + 32);
  CHECK(!transcode_ktx2_basis(truncated, TranscodeTarget::rgba8_uncompressed, bad, &err));
  CHECK(!err.empty());

  // 5. KTX2 file on disk -> AssetStore loader -> typed TranscodedTexture payload.
  {
    std::error_code ec;
    const auto path = std::filesystem::temp_directory_path(ec) / "poko_basis_codec_test_tex.ktx2";
    {
      std::FILE* file = std::fopen(path.string().c_str(), "wb");
      CHECK(file != nullptr);
      if (file) {
        CHECK(std::fwrite(ktx2_a.data(), 1, ktx2_a.size(), file) == ktx2_a.size());
        std::fclose(file);
      }
    }
    std::string load_error;
    auto direct = load_transcoded_texture(path, TranscodeTarget::bc7_rgba, &load_error);
    CHECK(direct != nullptr);
    CHECK(load_error.empty());
    TranscodedTexture reference;
    CHECK(transcode_ktx2_basis(ktx2_a, TranscodeTarget::bc7_rgba, reference, &err));
    if (direct && direct->mips.size() == reference.mips.size() && !direct->mips.empty()) {
      CHECK(direct->width == 64 && direct->height == 64 && direct->is_srgb);
      CHECK(direct->target == TranscodeTarget::bc7_rgba);
      CHECK(direct->mips[0].bytes == reference.mips[0].bytes);
    }

    AssetStore store;
    int loads = 0;
    const AssetLoader loader = [&](const std::string&) -> AssetPayload {
      ++loads;
      return load_transcoded_texture(path, TranscodeTarget::rgba8_uncompressed, nullptr);
    };
    std::string acquire_error;
    AssetHandle first = store.acquire("tex/checker", loader, &acquire_error);
    CHECK(first.valid());
    CHECK(loads == 1);
    auto payload = first.typed<TranscodedTexture>();
    CHECK(payload != nullptr);
    if (payload) {
      CHECK(payload->width == 64 && payload->height == 64);
      CHECK(payload->mips.size() == 7);
      CHECK(payload->target == TranscodeTarget::rgba8_uncompressed);
    }
    AssetHandle second = store.acquire("tex/checker", loader, &acquire_error);
    CHECK(second.valid());
    CHECK(loads == 1);
    CHECK(second.payload() == first.payload());

    std::string missing_error;
    auto missing = load_transcoded_texture(path.string() + ".missing",
                                           TranscodeTarget::bc7_rgba, &missing_error);
    CHECK(missing == nullptr);
    CHECK(!missing_error.empty());
    std::remove(path.string().c_str());
  }

  return g_failures == 0 ? 0 : 1;
}
