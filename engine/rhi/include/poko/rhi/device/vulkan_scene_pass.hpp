#pragma once
#include "poko/rhi/device/vulkan_clear_renderer.hpp"
#include "poko/rhi/device/vulkan_mesh_pass.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace poko::rhi {
class VulkanDiagnostics;

// P4 D4: instanced multi-mesh pass for real scenes — the scene-to-GPU wiring
// the cube demo's single-mesh pass cannot express. Several named meshes
// (AssetTable keys, uploaded from PMES), one instance buffer of column-major
// model matrices fed by the batcher's instance_matrices, and one instanced
// draw per batch into a single cleared frame. Vulkan-only, Diligent-typed,
// same ownership discipline as VulkanMeshPass: the renderer and diagnostic
// scope must outlive this object; a pass is bound to the first device used.
struct SceneBatch {
  std::uint32_t mesh_id = 0;
  std::uint32_t instance_offset = 0;
  std::uint32_t instance_count = 0;
};

class VulkanScenePass final {
 public:
  VulkanScenePass(const std::string& vertex_path, const std::string& fragment_path,
                  VulkanDiagnostics& diagnostics);
  ~VulkanScenePass();
  VulkanScenePass(const VulkanScenePass&) = delete;
  VulkanScenePass& operator=(const VulkanScenePass&) = delete;
  // Adds or replaces one mesh under a stable id (the scene builder's dense
  // upload id). Empty/invalid input clears that mesh; allocation failure
  // throws and preserves the previous state. Caller owns valid input arrays
  // for the duration of the call. Index counts must fit in uint32_t.
  void set_mesh(std::uint32_t mesh_id, const MeshVertex* vertices,
                std::size_t vertex_count, const std::uint32_t* indices,
                std::size_t index_count);
  // Instance model matrices (column-major mat4s) referenced by batches'
  // instance_offset/instance_count. Matrices are copied; call before draw.
  void set_instances(const std::array<float, 16>* matrices, std::size_t count);
  // ENG-20: column-major view*projection mat4 uploaded per draw. Until set,
  // the identity matrix is used.
  void set_view_proj(const float* mat16) noexcept;
  // Set the world-space direction from a surface toward the light. Invalid,
  // non-finite or zero vectors are rejected without changing the last value.
  [[nodiscard]] bool set_light_direction(float x, float y, float z) noexcept;
  // Clears once, draws every batch whose mesh exists, then presents.
  // Batches with an unknown or empty mesh id fail the frame closed.
  [[nodiscard]] RenderError draw_and_present(VulkanClearRenderer& renderer,
                                             std::span<const SceneBatch> batches) noexcept;
 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};
}  // namespace poko::rhi
