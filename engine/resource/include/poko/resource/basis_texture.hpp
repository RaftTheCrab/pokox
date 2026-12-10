// AST-02: KTX2 + Basis Universal texture pipeline (spec 15 "Texture
// handling").
//
// Studio encodes every source image once into a Basis-supercompressed KTX2
// chunk. The runtime never sees PNG/JPEG/TGA. On load the device transcodes
// that one chunk into whatever block format it can sample: ASTC on most
// mobile GL/ES and Vulkan parts, BC7 on desktop, ETC2 as the universal GL/ES
// floor, and uncompressed RGBA8 only when nothing else is available. That is
// the whole point of Basis - "one upload, universal compatibility".
//
// This header owns three things and nothing else:
//   1. the import settings and their defaults, including the mobile override
//   2. the deterministic import plan (mip chain, level count, import key)
//   3. the target-selection rule and the Vulkan/GL-ES parity check
//
// The basisu encoder, the KTX2 container writer and the runtime transcoder
// are separate concerns. `ktx2.hpp` still reads the uncompressed placeholder
// subset and explicitly refuses supercompression; this module is the plan a
// real encoder is driven by, so the two do not overlap.
//
// Parity rule (the AST-02 acceptance): for one source and one settings set,
// Vulkan and GL/ES must receive the SAME chunk and resolve the SAME base
// dimensions, the SAME mip level count and the SAME colour space. Only the
// block format may differ, because only that is a device capability. If the
// two APIs ever disagree about anything else, the pipeline has forked the
// asset and the chunk is no longer universal.
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace poko::resource {

// Spec 15 limit: "4,096 px converted texture".
inline constexpr std::uint32_t kMaxConvertedTextureSize = 4096;
// Spec 15 import setting: "Texture max size 512, 1K, 2K, 4K; default 2K,
// mobile override 1K".
inline constexpr std::uint32_t kDefaultTextureMaxSize = 2048;
inline constexpr std::uint32_t kMobileTextureMaxSize = 1024;
// "Texture streaming on/off, on above 1K".
inline constexpr std::uint32_t kStreamingThresholdSize = 1024;

enum class TextureError : std::uint8_t {
  none,
  empty_source,        // zero width or height
  source_too_large,    // over the 4,096 px converted cap before clamping
  invalid_max_size,    // not one of 512 / 1024 / 2048 / 4096
  invalid_source_hash, // import key needs a non-empty source digest
  no_transcode_target, // the device cannot sample anything, not even RGBA8
};

[[nodiscard]] inline const char* texture_error_name(TextureError error) {
  switch (error) {
    case TextureError::none: return "none";
    case TextureError::empty_source: return "empty_source";
    case TextureError::source_too_large: return "source_too_large";
    case TextureError::invalid_max_size: return "invalid_max_size";
    case TextureError::invalid_source_hash: return "invalid_source_hash";
    case TextureError::no_transcode_target: return "no_transcode_target";
  }
  return "unknown";
}

// Basis supercompression mode. ETC1S is small and lossy, the default for
// albedo and UI art; UASTC is larger and near-lossless, which normal and
// roughness maps need because their channels are data, not colour.
enum class BasisMode : std::uint8_t { etc1s, uastc };

// Spec 15: "Color space declared in .meta: sRGB for albedo, linear for
// normal and roughness." The colour space is part of the import key, so the
// same pixels imported as sRGB and as linear are two different chunks.
enum class ColorSpace : std::uint8_t { srgb, linear };

// The graphics API asking for a transcode. Present only so parity can be
// asserted between the two shipping backends; it never changes the chunk.
enum class GraphicsApi : std::uint8_t { vulkan, gles };

// What the device can actually sample. These are runtime capability bits,
// not import settings.
struct GpuCaps {
  bool astc_ldr = false;  // ASTC 4x4 LDR
  bool bc7 = false;       // desktop BPTC
  bool etc2 = false;      // the GL/ES 3.0 floor
};

enum class TranscodeTarget : std::uint8_t {
  astc_4x4_rgba,
  bc7_rgba,
  etc2_rgba,
  rgba8_uncompressed,  // last resort; 4x the memory of a block format
};

[[nodiscard]] inline const char* transcode_target_name(TranscodeTarget target) {
  switch (target) {
    case TranscodeTarget::astc_4x4_rgba: return "astc_4x4_rgba";
    case TranscodeTarget::bc7_rgba: return "bc7_rgba";
    case TranscodeTarget::etc2_rgba: return "etc2_rgba";
    case TranscodeTarget::rgba8_uncompressed: return "rgba8_uncompressed";
  }
  return "unknown";
}

// True when the target is a GPU block format rather than raw pixels.
[[nodiscard]] inline bool is_block_compressed(TranscodeTarget target) {
  return target != TranscodeTarget::rgba8_uncompressed;
}

struct TextureImportSettings {
  std::uint32_t max_size = kDefaultTextureMaxSize;
  bool mipmaps = true;
  BasisMode mode = BasisMode::etc1s;
  ColorSpace color_space = ColorSpace::srgb;
  // Streaming defaults on above 1K; `streaming_override` forces it either
  // way when the developer sets the switch explicitly in `.meta`.
  bool streaming_override_set = false;
  bool streaming_override = false;

  [[nodiscard]] bool operator==(const TextureImportSettings&) const = default;
};

// The mobile override from spec 15: the same settings, clamped to 1K.
[[nodiscard]] inline TextureImportSettings mobile_profile(TextureImportSettings settings) {
  settings.max_size = std::min(settings.max_size, kMobileTextureMaxSize);
  return settings;
}

struct MipLevel {
  std::uint32_t width = 0;
  std::uint32_t height = 0;

  [[nodiscard]] bool operator==(const MipLevel&) const = default;
};

// The deterministic result of importing one source image with one settings
// set. This is what gets encoded into a single Basis KTX2 chunk.
struct TexturePlan {
  std::uint32_t width = 0;   // after clamping to max_size
  std::uint32_t height = 0;
  BasisMode mode = BasisMode::etc1s;
  ColorSpace color_space = ColorSpace::srgb;
  bool streaming = false;
  std::vector<MipLevel> mips;  // index 0 is the base level
  std::string import_key;      // same source + same settings => same key
  TextureError error = TextureError::none;

  [[nodiscard]] bool ok() const { return error == TextureError::none; }
  [[nodiscard]] std::size_t level_count() const { return mips.size(); }
};

namespace basis_detail {

[[nodiscard]] inline bool is_valid_max_size(std::uint32_t size) {
  return size == 512 || size == 1024 || size == 2048 || size == 4096;
}

// Halve, never below 1, which is the standard full mip chain.
[[nodiscard]] inline std::uint32_t next_mip(std::uint32_t extent) {
  return extent > 1 ? extent / 2 : 1;
}

// Clamps the long edge to `max_size` and scales the short edge with it, so
// the aspect ratio survives the clamp. Integer maths only: the same input
// gives the same output on every machine.
inline void clamp_to_max(std::uint32_t& width, std::uint32_t& height, std::uint32_t max_size) {
  const std::uint32_t longest = std::max(width, height);
  if (longest <= max_size) return;
  const std::uint64_t w = static_cast<std::uint64_t>(width) * max_size / longest;
  const std::uint64_t h = static_cast<std::uint64_t>(height) * max_size / longest;
  width = static_cast<std::uint32_t>(std::max<std::uint64_t>(w, 1));
  height = static_cast<std::uint32_t>(std::max<std::uint64_t>(h, 1));
}

[[nodiscard]] inline const char* mode_token(BasisMode mode) {
  return mode == BasisMode::uastc ? "uastc" : "etc1s";
}

[[nodiscard]] inline const char* color_token(ColorSpace space) {
  return space == ColorSpace::srgb ? "srgb" : "linear";
}

inline void append_uint(std::string& out, std::uint64_t value) {
  char buffer[21];
  std::size_t length = 0;
  if (value == 0) {
    buffer[length++] = '0';
  } else {
    while (value > 0 && length < sizeof(buffer)) {
      buffer[length++] = static_cast<char>('0' + (value % 10));
      value /= 10;
    }
  }
  while (length > 0) out.push_back(buffer[--length]);
}

}  // namespace basis_detail

// Whether this plan streams. Spec 15 defaults streaming on above 1K; an
// explicit `.meta` switch wins over the default either way.
[[nodiscard]] inline bool resolve_streaming(const TextureImportSettings& settings,
                                            std::uint32_t width, std::uint32_t height) {
  if (settings.streaming_override_set) return settings.streaming_override;
  return std::max(width, height) > kStreamingThresholdSize;
}

// Builds the import plan. `source_hash` is the digest of the source file
// bytes (the importer already computes one for the `.meta` sidecar); it is
// folded into the import key so re-importing unchanged source with unchanged
// settings yields the same CID, which is spec 15's determinism contract.
[[nodiscard]] inline TexturePlan plan_texture(std::uint32_t source_width,
                                              std::uint32_t source_height,
                                              const TextureImportSettings& settings,
                                              std::string_view source_hash) {
  TexturePlan plan;
  plan.mode = settings.mode;
  plan.color_space = settings.color_space;

  if (source_width == 0 || source_height == 0) {
    plan.error = TextureError::empty_source;
    return plan;
  }
  if (source_width > kMaxConvertedTextureSize || source_height > kMaxConvertedTextureSize) {
    plan.error = TextureError::source_too_large;
    return plan;
  }
  if (!basis_detail::is_valid_max_size(settings.max_size)) {
    plan.error = TextureError::invalid_max_size;
    return plan;
  }
  if (source_hash.empty()) {
    plan.error = TextureError::invalid_source_hash;
    return plan;
  }

  std::uint32_t width = source_width;
  std::uint32_t height = source_height;
  basis_detail::clamp_to_max(width, height, settings.max_size);
  plan.width = width;
  plan.height = height;
  plan.streaming = resolve_streaming(settings, width, height);

  plan.mips.push_back(MipLevel{width, height});
  if (settings.mipmaps) {
    std::uint32_t w = width;
    std::uint32_t h = height;
    while (w > 1 || h > 1) {
      w = basis_detail::next_mip(w);
      h = basis_detail::next_mip(h);
      plan.mips.push_back(MipLevel{w, h});
    }
  }

  // Fixed field order, no timestamps, no paths: the key is a pure function
  // of the source bytes and the settings that change the encoded output.
  // `streaming` is deliberately absent - it is a delivery hint, not part of
  // the bytes, so toggling it must not invalidate the CID.
  std::string key = "ast02:";
  key.append(source_hash);
  key.append(":w=");
  basis_detail::append_uint(key, plan.width);
  key.append(":h=");
  basis_detail::append_uint(key, plan.height);
  key.append(":mips=");
  basis_detail::append_uint(key, plan.mips.size());
  key.append(":mode=");
  key.append(basis_detail::mode_token(settings.mode));
  key.append(":cs=");
  key.append(basis_detail::color_token(settings.color_space));
  plan.import_key = std::move(key);
  return plan;
}

// Target selection. Preference order is fixed and shared by both APIs:
// ASTC, then BC7, then ETC2, then uncompressed. UASTC content prefers ASTC
// and BC7 because those keep its higher quality; ETC1S transcodes cleanly to
// any of them. The order never depends on `api` - only on what the device
// reports - which is exactly why one chunk serves both backends.
[[nodiscard]] inline TranscodeTarget select_target(BasisMode mode, const GpuCaps& caps) {
  (void)mode;
  if (caps.astc_ldr) return TranscodeTarget::astc_4x4_rgba;
  if (caps.bc7) return TranscodeTarget::bc7_rgba;
  if (caps.etc2) return TranscodeTarget::etc2_rgba;
  return TranscodeTarget::rgba8_uncompressed;
}

// What one device ends up sampling for a given plan.
struct TranscodeResult {
  GraphicsApi api = GraphicsApi::vulkan;
  TranscodeTarget target = TranscodeTarget::rgba8_uncompressed;
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::size_t level_count = 0;
  ColorSpace color_space = ColorSpace::srgb;
  TextureError error = TextureError::none;

  [[nodiscard]] bool ok() const { return error == TextureError::none; }
};

[[nodiscard]] inline TranscodeResult transcode_for(const TexturePlan& plan, GraphicsApi api,
                                                   const GpuCaps& caps) {
  TranscodeResult out;
  out.api = api;
  if (!plan.ok() || plan.mips.empty()) {
    out.error = plan.ok() ? TextureError::empty_source : plan.error;
    return out;
  }
  out.target = select_target(plan.mode, caps);
  out.width = plan.width;
  out.height = plan.height;
  out.level_count = plan.mips.size();
  out.color_space = plan.color_space;
  return out;
}

// The AST-02 acceptance predicate. Two devices on different APIs agree when
// they got the same asset: same base size, same mip count, same colour
// space. The block format is allowed - and expected - to differ, because
// that is the one thing Basis exists to absorb.
[[nodiscard]] inline bool has_api_parity(const TranscodeResult& a, const TranscodeResult& b) {
  return a.ok() && b.ok() && a.width == b.width && a.height == b.height &&
         a.level_count == b.level_count && a.color_space == b.color_space;
}

// Convenience: plan once, transcode for a Vulkan device and a GL/ES device,
// and report whether the single chunk served both.
[[nodiscard]] inline bool transcodes_identically(const TexturePlan& plan,
                                                 const GpuCaps& vulkan_caps,
                                                 const GpuCaps& gles_caps) {
  const TranscodeResult vk = transcode_for(plan, GraphicsApi::vulkan, vulkan_caps);
  const TranscodeResult gl = transcode_for(plan, GraphicsApi::gles, gles_caps);
  return has_api_parity(vk, gl);
}

}  // namespace poko::resource
