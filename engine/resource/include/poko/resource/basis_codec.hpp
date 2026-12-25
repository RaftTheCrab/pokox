#pragma once

#include "poko/resource/basis_texture.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace poko::resource {

// Runtime KTX2 + Basis Universal transcoder (AST-02).
// Wraps basist::ktx2_transcoder to decode a single supercompressed KTX2
// asset into the GPU-native block format selected by basis_texture.hpp.

struct TranscodedMip {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t row_pitch_bytes = 0;
  std::vector<std::uint8_t> bytes;
};

struct TranscodedTexture {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  TranscodeTarget target = TranscodeTarget::rgba8_uncompressed;
  bool is_srgb = false;
  std::vector<TranscodedMip> mips;
};

// Transcodes all mip levels of a 2D KTX2+Basis texture into `target`.
// Returns false and writes a diagnostic message to `error` (if non-null)
// on truncated/malformed input or unsupported texture dimensions.
[[nodiscard]] bool transcode_ktx2_basis(std::span<const std::uint8_t> ktx2_bytes,
                                        TranscodeTarget target,
                                        TranscodedTexture& out,
                                        std::string* error = nullptr) noexcept;

// Reads a KTX2 file from disk and transcodes it for `target`. The returned
// shared_ptr<TranscodedTexture> is the payload shape an AssetStore loader
// installs and hands back through AssetHandle::typed<TranscodedTexture>().
[[nodiscard]] std::shared_ptr<TranscodedTexture> load_transcoded_texture(
    const std::filesystem::path& path,
    TranscodeTarget target,
    std::string* error = nullptr) noexcept;

}  // namespace poko::resource
