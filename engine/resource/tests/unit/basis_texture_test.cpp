// AST-02 acceptance: one Basis KTX2 chunk serves Vulkan and GL/ES, the
// import plan is deterministic, and the spec-15 settings behave.
#include "poko/resource/basis_texture.hpp"

#include <cstdio>
#include <string>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using namespace poko::resource;

constexpr char kHash[] = "9f2c1ab4d7e05513";
}  // namespace

int main() {
  // --- Mip chain and clamping -------------------------------------------
  {
    TextureImportSettings settings;  // 2K, mips on, etc1s, srgb
    const TexturePlan plan = plan_texture(2048, 2048, settings, kHash);
    CHECK(plan.ok());
    CHECK(plan.width == 2048 && plan.height == 2048);
    // 2048 -> 1 is 12 halvings, so 12 levels total.
    CHECK(plan.level_count() == 12);
    CHECK(plan.mips.front() == (MipLevel{2048, 2048}));
    CHECK(plan.mips.back() == (MipLevel{1, 1}));
    CHECK(plan.streaming);  // above the 1K streaming threshold
  }
  {
    // A 4K source under the default 2K setting is clamped, and a
    // non-square source keeps its aspect ratio.
    TextureImportSettings settings;
    const TexturePlan plan = plan_texture(4096, 2048, settings, kHash);
    CHECK(plan.ok() && plan.width == 2048 && plan.height == 1024);
  }
  {
    TextureImportSettings settings;
    settings.mipmaps = false;
    const TexturePlan plan = plan_texture(512, 256, settings, kHash);
    CHECK(plan.ok() && plan.level_count() == 1);
    CHECK(!plan.streaming);  // 512 is at or below the 1K threshold
  }

  // --- Mobile override ---------------------------------------------------
  {
    TextureImportSettings desktop;
    const TextureImportSettings mobile = mobile_profile(desktop);
    CHECK(mobile.max_size == kMobileTextureMaxSize);
    const TexturePlan plan = plan_texture(4096, 4096, mobile, kHash);
    CHECK(plan.ok() && plan.width == 1024 && plan.height == 1024);
    // 1024 is not ABOVE the 1K threshold, so streaming stays off.
    CHECK(!plan.streaming);
  }

  // --- Streaming override wins over the default -------------------------
  {
    TextureImportSettings settings;
    settings.streaming_override_set = true;
    settings.streaming_override = false;
    const TexturePlan big = plan_texture(2048, 2048, settings, kHash);
    CHECK(big.ok() && !big.streaming);

    settings.streaming_override = true;
    const TexturePlan small = plan_texture(256, 256, settings, kHash);
    CHECK(small.ok() && small.streaming);
  }

  // --- Determinism: same source + same settings => same key -------------
  {
    TextureImportSettings settings;
    const TexturePlan a = plan_texture(1024, 512, settings, kHash);
    const TexturePlan b = plan_texture(1024, 512, settings, kHash);
    CHECK(a.ok() && b.ok() && a.import_key == b.import_key);
    CHECK(!a.import_key.empty());

    // Changed source bytes change the key.
    const TexturePlan other_source = plan_texture(1024, 512, settings, "0000000000000001");
    CHECK(other_source.ok() && other_source.import_key != a.import_key);

    // Changed colour space changes the key: same pixels, different asset.
    TextureImportSettings linear = settings;
    linear.color_space = ColorSpace::linear;
    const TexturePlan c = plan_texture(1024, 512, linear, kHash);
    CHECK(c.ok() && c.import_key != a.import_key);

    // Changed Basis mode changes the key.
    TextureImportSettings uastc = settings;
    uastc.mode = BasisMode::uastc;
    const TexturePlan d = plan_texture(1024, 512, uastc, kHash);
    CHECK(d.ok() && d.import_key != a.import_key);

    // Mipmaps off changes the level count, so it changes the key.
    TextureImportSettings nomips = settings;
    nomips.mipmaps = false;
    const TexturePlan e = plan_texture(1024, 512, nomips, kHash);
    CHECK(e.ok() && e.import_key != a.import_key);

    // Streaming is a delivery hint, not bytes: it must NOT change the CID.
    TextureImportSettings streamed = settings;
    streamed.streaming_override_set = true;
    streamed.streaming_override = true;
    const TexturePlan f = plan_texture(1024, 512, streamed, kHash);
    CHECK(f.ok() && f.import_key == a.import_key);
  }

  // --- Rejections --------------------------------------------------------
  {
    TextureImportSettings settings;
    CHECK(plan_texture(0, 64, settings, kHash).error == TextureError::empty_source);
    CHECK(plan_texture(64, 0, settings, kHash).error == TextureError::empty_source);
    CHECK(plan_texture(8192, 64, settings, kHash).error == TextureError::source_too_large);
    CHECK(plan_texture(64, 64, settings, "").error == TextureError::invalid_source_hash);

    TextureImportSettings bad = settings;
    bad.max_size = 1500;  // not one of 512/1K/2K/4K
    CHECK(plan_texture(64, 64, bad, kHash).error == TextureError::invalid_max_size);
  }

  // --- Target selection --------------------------------------------------
  {
    const GpuCaps all{true, true, true};
    CHECK(select_target(BasisMode::etc1s, all) == TranscodeTarget::astc_4x4_rgba);
    CHECK(select_target(BasisMode::uastc, all) == TranscodeTarget::astc_4x4_rgba);

    const GpuCaps desktop{false, true, false};
    CHECK(select_target(BasisMode::uastc, desktop) == TranscodeTarget::bc7_rgba);

    const GpuCaps es3{false, false, true};
    CHECK(select_target(BasisMode::etc1s, es3) == TranscodeTarget::etc2_rgba);

    const GpuCaps nothing{};
    CHECK(select_target(BasisMode::etc1s, nothing) == TranscodeTarget::rgba8_uncompressed);
    CHECK(!is_block_compressed(TranscodeTarget::rgba8_uncompressed));
    CHECK(is_block_compressed(TranscodeTarget::etc2_rgba));
  }

  // --- ACCEPTANCE: Vulkan and GL/ES parity ------------------------------
  {
    TextureImportSettings settings;
    const TexturePlan plan = plan_texture(2048, 1024, settings, kHash);
    CHECK(plan.ok());

    // Desktop Vulkan (BC7) against an Android GL/ES 3.0 part (ETC2 only):
    // different block formats, same asset.
    const GpuCaps desktop_vulkan{false, true, false};
    const GpuCaps mobile_gles{false, false, true};
    const TranscodeResult vk = transcode_for(plan, GraphicsApi::vulkan, desktop_vulkan);
    const TranscodeResult gl = transcode_for(plan, GraphicsApi::gles, mobile_gles);
    CHECK(vk.ok() && gl.ok());
    CHECK(vk.target != gl.target);  // the one legitimate difference
    CHECK(has_api_parity(vk, gl));
    CHECK(vk.width == 2048 && gl.width == 2048);
    CHECK(vk.level_count == gl.level_count && vk.level_count == plan.level_count());
    CHECK(vk.color_space == gl.color_space);
    CHECK(transcodes_identically(plan, desktop_vulkan, mobile_gles));

    // Mobile Vulkan and mobile GL/ES on the same ASTC part: identical in
    // every respect including the block format.
    const GpuCaps astc{true, false, true};
    const TranscodeResult vk_astc = transcode_for(plan, GraphicsApi::vulkan, astc);
    const TranscodeResult gl_astc = transcode_for(plan, GraphicsApi::gles, astc);
    CHECK(has_api_parity(vk_astc, gl_astc) && vk_astc.target == gl_astc.target);

    // Even the no-capability floor keeps parity: both fall back to RGBA8.
    const GpuCaps nothing{};
    CHECK(transcodes_identically(plan, nothing, nothing));

    // UASTC normal maps declared linear keep parity too, and stay linear on
    // both APIs - a backend must never silently re-interpret colour space.
    TextureImportSettings normal_map;
    normal_map.mode = BasisMode::uastc;
    normal_map.color_space = ColorSpace::linear;
    const TexturePlan nm = plan_texture(1024, 1024, normal_map, kHash);
    CHECK(nm.ok());
    const TranscodeResult nm_vk = transcode_for(nm, GraphicsApi::vulkan, desktop_vulkan);
    const TranscodeResult nm_gl = transcode_for(nm, GraphicsApi::gles, mobile_gles);
    CHECK(has_api_parity(nm_vk, nm_gl));
    CHECK(nm_vk.color_space == ColorSpace::linear && nm_gl.color_space == ColorSpace::linear);
  }

  // --- A failed plan never claims parity --------------------------------
  {
    TextureImportSettings settings;
    const TexturePlan bad = plan_texture(0, 0, settings, kHash);
    const GpuCaps caps{true, true, true};
    CHECK(!transcode_for(bad, GraphicsApi::vulkan, caps).ok());
    CHECK(!transcodes_identically(bad, caps, caps));
  }

  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("AST-02 KTX2 + Basis pipeline: Vulkan and GL/ES parity passed");
  return 0;
}
