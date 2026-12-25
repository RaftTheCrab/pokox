#pragma once

#include "poko/resource/basis_texture.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>

namespace poko::assetpack {

// AST-02 Studio encoder: compresses tightly packed RGBA8 pixels into a
// Basis-supercompressed KTX2 byte stream according to TextureImportSettings.
// Deterministic across runs for identical pixels + settings.
[[nodiscard]] bool encode_ktx2_basis(std::span<const std::uint8_t> rgba8_pixels,
                                     std::uint32_t width,
                                     std::uint32_t height,
                                     const resource::TextureImportSettings& settings,
                                     std::vector<std::uint8_t>& out_ktx2,
                                     std::string* error = nullptr) noexcept;

}  // namespace poko::assetpack
