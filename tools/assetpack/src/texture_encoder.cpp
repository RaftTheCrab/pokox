#include "poko/assetpack/texture_encoder.hpp"

#include "basisu_comp.h"

#include <cstring>
#include <mutex>

namespace poko::assetpack {
namespace {

void ensure_encoder_init() noexcept {
  static std::once_flag flag;
  std::call_once(flag, []() { basisu::basisu_encoder_init(); });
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

}  // namespace

bool encode_ktx2_basis(std::span<const std::uint8_t> rgba8_pixels,
                       std::uint32_t width,
                       std::uint32_t height,
                       const resource::TextureImportSettings& settings,
                       std::vector<std::uint8_t>& out_ktx2,
                       std::string* error) noexcept {
  if (error) error->clear();
  out_ktx2.clear();

  const resource::TexturePlan plan = resource::plan_texture(width, height, settings, "raw-rgba8");
  if (!plan.ok()) {
    return set_error(error, resource::texture_error_name(plan.error));
  }

  const std::size_t expected_bytes =
      static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
  if (rgba8_pixels.size() != expected_bytes) {
    return set_error(error, "RGBA8 buffer size does not match width * height * 4");
  }

  try {
    ensure_encoder_init();

    // Single-worker job pool guarantees deterministic encoding order.
    basisu::job_pool jpool(1);

    basisu::basis_compressor_params params;
    params.m_pJob_pool = &jpool;
    params.m_create_ktx2_file = true;
    params.m_uastc = (settings.mode == resource::BasisMode::uastc);
    params.m_quality_level = 128;
    params.m_mip_gen = settings.mipmaps;
    const bool is_srgb = (settings.color_space == resource::ColorSpace::srgb);
    params.m_perceptual = is_srgb;
    params.m_mip_srgb = is_srgb;
    params.m_ktx2_and_basis_srgb_transfer_function = is_srgb;
    params.m_ktx2_uastc_supercompression =
        params.m_uastc ? basist::KTX2_SS_ZSTANDARD : basist::KTX2_SS_NONE;
    params.m_multithreading = false;
    params.m_status_output = false;

    if (plan.width != width || plan.height != height) {
      params.m_resample_width = plan.width;
      params.m_resample_height = plan.height;
    }

    basisu::image img(width, height);
    std::memcpy(img.get_ptr(), rgba8_pixels.data(), expected_bytes);
    params.m_source_images.push_back(std::move(img));

    basisu::basis_compressor comp;
    if (!comp.init(params)) {
      return set_error(error, "basis_compressor::init failed");
    }

    const basisu::basis_compressor::error_code rc = comp.process();
    if (rc != basisu::basis_compressor::cECSuccess) {
      return set_error(error, "basis_compressor::process failed");
    }

    const basisu::uint8_vec& ktx2 = comp.get_output_ktx2_file();
    if (ktx2.empty()) {
      return set_error(error, "basis_compressor produced empty KTX2 output");
    }

    out_ktx2.assign(ktx2.begin(), ktx2.end());
    return true;
  } catch (...) {
    out_ktx2.clear();
    return set_error(error, "unexpected exception during Basis encode");
  }
}

}  // namespace poko::assetpack
