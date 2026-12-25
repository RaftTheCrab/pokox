#pragma once

#include "poko/resource/basis_codec.hpp"
#include "poko/rhi/device/vulkan_scene_pass.hpp"

#include <optional>

namespace poko::render {

// R2: adapts a transcoded KTX2/Basis texture (resource layer — the payload an
// AssetStore loader returns) to the VulkanScenePass texture description. rhi
// does not see the resource types, so this is the one place they meet.
// Targets the Vulkan backend cannot create (ASTC, ETC2) return nullopt.
[[nodiscard]] inline std::optional<rhi::SceneTextureDesc> scene_texture_from_transcoded(
    const resource::TranscodedTexture& texture) {
  rhi::SceneTextureDesc desc;
  switch (texture.target) {
    case resource::TranscodeTarget::rgba8_uncompressed:
      desc.format = texture.is_srgb ? rhi::SceneTextureFormat::rgba8_srgb
                                    : rhi::SceneTextureFormat::rgba8_unorm;
      break;
    case resource::TranscodeTarget::bc7_rgba:
      desc.format = texture.is_srgb ? rhi::SceneTextureFormat::bc7_srgb
                                    : rhi::SceneTextureFormat::bc7_unorm;
      break;
    default:
      return std::nullopt;
  }
  if (texture.mips.empty() || texture.width == 0 || texture.height == 0) return std::nullopt;
  desc.mips.reserve(texture.mips.size());
  for (const resource::TranscodedMip& mip : texture.mips) {
    rhi::SceneTextureMip out;
    out.width = mip.width;
    out.height = mip.height;
    out.row_pitch_bytes = mip.row_pitch_bytes;
    out.data = mip.bytes.data();
    out.size = mip.bytes.size();
    desc.mips.push_back(out);
  }
  return desc;
}

}  // namespace poko::render
