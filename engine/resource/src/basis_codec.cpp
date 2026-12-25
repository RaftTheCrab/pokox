#include "poko/resource/basis_codec.hpp"

#include "basisu_transcoder.h"

#include <filesystem>
#include <fstream>
#include <memory>
#include <mutex>
#include <utility>
#include <vector>

namespace poko::resource {
namespace {

void ensure_transcoder_init() noexcept {
  static std::once_flag flag;
  std::call_once(flag, []() { basist::basisu_transcoder_init(); });
}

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

basist::transcoder_texture_format to_basist_format(TranscodeTarget target) noexcept {
  switch (target) {
    case TranscodeTarget::astc_4x4_rgba:      return basist::transcoder_texture_format::cTFASTC_4x4_RGBA;
    case TranscodeTarget::bc7_rgba:           return basist::transcoder_texture_format::cTFBC7_RGBA;
    case TranscodeTarget::etc2_rgba:          return basist::transcoder_texture_format::cTFETC2_RGBA;
    case TranscodeTarget::rgba8_uncompressed: return basist::transcoder_texture_format::cTFRGBA32;
  }
  return basist::transcoder_texture_format::cTFRGBA32;
}

}  // namespace

bool transcode_ktx2_basis(std::span<const std::uint8_t> ktx2_bytes,
                          TranscodeTarget target,
                          TranscodedTexture& out,
                          std::string* error) noexcept {
  if (error) error->clear();
  out = TranscodedTexture{};

  if (ktx2_bytes.empty()) {
    return set_error(error, "empty KTX2 buffer");
  }
  if (ktx2_bytes.size() > 0xFFFFFFFFu) {
    return set_error(error, "KTX2 buffer exceeds 4 GiB limit");
  }

  try {
    ensure_transcoder_init();

    basist::ktx2_transcoder transcoder;
    if (!transcoder.init(ktx2_bytes.data(), static_cast<std::uint32_t>(ktx2_bytes.size()))) {
      return set_error(error, "invalid or truncated KTX2/Basis header");
    }

    if (transcoder.get_faces() != 1 || transcoder.get_layers() != 0) {
      return set_error(error, "only non-array 2D KTX2 textures are supported");
    }

    if (!transcoder.start_transcoding()) {
      return set_error(error, "Basis start_transcoding failed");
    }

    const basist::transcoder_texture_format fmt = to_basist_format(target);
    const std::uint32_t level_count = transcoder.get_levels();
    if (level_count == 0) {
      return set_error(error, "KTX2 texture has zero mip levels");
    }

    out.width = transcoder.get_width();
    out.height = transcoder.get_height();
    out.target = target;
    out.is_srgb = transcoder.get_dfd_transfer_func() == basist::KTX2_KHR_DF_TRANSFER_SRGB;
    out.mips.reserve(level_count);

    for (std::uint32_t level = 0; level < level_count; ++level) {
      basist::ktx2_image_level_info info{};
      if (!transcoder.get_image_level_info(info, level, 0, 0)) {
        return set_error(error, "failed to read KTX2 mip level info");
      }

      TranscodedMip mip;
      mip.width = info.m_orig_width;
      mip.height = info.m_orig_height;

      std::uint32_t output_elements = 0;
      if (target == TranscodeTarget::rgba8_uncompressed) {
        output_elements = info.m_orig_width * info.m_orig_height;
        mip.row_pitch_bytes = info.m_orig_width * 4u;
        mip.bytes.resize(static_cast<std::size_t>(output_elements) * 4u);
      } else {
        const std::uint32_t bytes_per_block = basist::basis_get_bytes_per_block_or_pixel(fmt);
        output_elements = info.m_total_blocks;
        mip.row_pitch_bytes = info.m_num_blocks_x * bytes_per_block;
        mip.bytes.resize(static_cast<std::size_t>(info.m_total_blocks) * bytes_per_block);
      }

      if (!transcoder.transcode_image_level(level, 0, 0, mip.bytes.data(), output_elements, fmt)) {
        return set_error(error, "Basis transcode_image_level failed");
      }

      out.mips.push_back(std::move(mip));
    }

    return true;
  } catch (...) {
    out = TranscodedTexture{};
    return set_error(error, "unexpected exception during Basis transcode");
  }
}

std::shared_ptr<TranscodedTexture> load_transcoded_texture(const std::filesystem::path& path,
                                                           TranscodeTarget target,
                                                           std::string* error) noexcept {
  if (error) error->clear();
  try {
    std::ifstream in(path, std::ios::binary | std::ios::ate);
    if (!in) {
      set_error(error, "texture file cannot be opened");
      return nullptr;
    }
    const std::streamoff size = in.tellg();
    if (size < 0) {
      set_error(error, "texture file cannot be sized");
      return nullptr;
    }
    in.seekg(0);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(size));
    if (size > 0 && !in.read(reinterpret_cast<char*>(bytes.data()), size)) {
      set_error(error, "texture file read failed");
      return nullptr;
    }
    auto texture = std::make_shared<TranscodedTexture>();
    if (!transcode_ktx2_basis(bytes, target, *texture, error)) return nullptr;
    return texture;
  } catch (...) {
    set_error(error, "unexpected exception while loading texture");
    return nullptr;
  }
}

}  // namespace poko::resource
