#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

namespace poko::rhi {
// Types shared by every scene pass backend (Vulkan on Windows, OpenGL ES 3
// on Android): vertex layout, instanced draw batches and base-colour texture
// input. Kept free of backend types so either pass can include this header.

// ENG-19: indexed geometry pass — position + normal + PMES v3 uv.
struct MeshVertex {
  float position[3];
  float normal[3];
  float uv[2];  // PMES v3 texture coordinates; zero when the mesh has no uvs
};
static_assert(sizeof(MeshVertex) == 32, "mesh vertex layout must match shader input");

// P4 D4: one instanced draw — a mesh id and a slice of the instance buffer.
struct SceneBatch {
  std::uint32_t mesh_id = 0;
  std::uint32_t instance_offset = 0;
  std::uint32_t instance_count = 0;
};

// R2: base-colour texture sampled by the scene fragment shader with
// MeshVertex::uv. Only formats the backends can create are listed.
enum class SceneTextureFormat : std::uint8_t {
  rgba8_unorm,
  rgba8_srgb,
  bc7_unorm,
  bc7_srgb,
};
struct SceneTextureMip {
  std::uint32_t width = 0;
  std::uint32_t height = 0;
  std::uint32_t row_pitch_bytes = 0;
  const std::uint8_t* data = nullptr;
  std::size_t size = 0;
};
struct SceneTextureDesc {
  SceneTextureFormat format = SceneTextureFormat::rgba8_unorm;
  std::vector<SceneTextureMip> mips;  // level 0 first, full mip chain
};
}  // namespace poko::rhi
