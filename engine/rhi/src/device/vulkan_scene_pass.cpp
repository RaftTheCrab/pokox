// P4 D4: instanced multi-mesh scene pass. Mirrors vulkan_mesh_pass.cpp —
// immutable per-mesh vertex/index buffers, a dynamic instance matrix buffer,
// one pipeline — extended with a per-instance model matrix attribute (four
// instance-rate vec4s on buffer slot 1) and one DrawIndexedInstanced per batch.
#include "poko/rhi/device/vulkan_scene_pass.hpp"
#include "poko/rhi/debug/vulkan_diagnostics.hpp"
#include "poko/rhi/directional_light.hpp"
#include "read_spirv.hpp"
#include <EngineFactoryVk.h>
#include <RefCntAutoPtr.hpp>
#include <Buffer.h>
#include <InputLayout.h>
#include <cstdint>
#include <cstring>
#include <limits>
#include <unordered_map>
#include <utility>

namespace poko::rhi {
namespace {
constexpr Diligent::Uint32 kVertexStride = sizeof(MeshVertex);     // 24
constexpr Diligent::Uint32 kInstanceStride = sizeof(float) * 16;   // 64
}  // namespace

struct VulkanScenePass::Impl {
  std::vector<std::uint32_t> vertex, fragment;
  VulkanDiagnostics& diagnostics;
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipeline;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> camera_buffer, light_buffer;
  Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> binding;
  DirectionalLight light;
  // One dynamic buffer of column-major model matrices; mapped per frame.
  Diligent::RefCntAutoPtr<Diligent::IBuffer> instance_buffer;
  std::vector<std::array<float, 16>> instance_matrices;

  struct MeshData {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
    Diligent::RefCntAutoPtr<Diligent::IBuffer> vertex_buffer, index_buffer;
  };
  std::unordered_map<std::uint32_t, MeshData> meshes;

  Diligent::TEXTURE_FORMAT format = Diligent::TEX_FORMAT_UNKNOWN;
  Diligent::TEXTURE_FORMAT depth_format = Diligent::TEX_FORMAT_UNKNOWN;
  Diligent::IRenderDevice* owner = nullptr;
  std::array<float, 16> view_proj{1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                                  0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};

  Impl(const std::string& vs, const std::string& fs, VulkanDiagnostics& d)
      : vertex(detail::read_spirv(vs)), fragment(detail::read_spirv(fs)), diagnostics(d) {}

  bool failed() const noexcept { return diagnostics.messages().errors != 0; }

  // Creates the mesh's immutable buffers on first use after set_mesh().
  RenderError upload_mesh(Diligent::IRenderDevice& device, MeshData& mesh) {
    Diligent::RefCntAutoPtr<Diligent::IBuffer> created_vertices, created_indices;
    Diligent::BufferDesc vb_desc{};
    vb_desc.Name = "Poko scene mesh vertices";
    vb_desc.Size = mesh.vertices.size() * kVertexStride;
    vb_desc.BindFlags = Diligent::BIND_VERTEX_BUFFER;
    vb_desc.Usage = Diligent::USAGE_IMMUTABLE;
    Diligent::BufferData vb_data{mesh.vertices.data(), vb_desc.Size, nullptr};
    device.CreateBuffer(vb_desc, &vb_data, &created_vertices);
    if (!created_vertices || failed()) return RenderError::backend_failure;
    Diligent::BufferDesc ib_desc{};
    ib_desc.Name = "Poko scene mesh indices";
    ib_desc.Size = mesh.indices.size() * sizeof(std::uint32_t);
    ib_desc.BindFlags = Diligent::BIND_INDEX_BUFFER;
    ib_desc.Usage = Diligent::USAGE_IMMUTABLE;
    Diligent::BufferData ib_data{mesh.indices.data(), ib_desc.Size, nullptr};
    device.CreateBuffer(ib_desc, &ib_data, &created_indices);
    if (!created_indices || failed()) return RenderError::backend_failure;
    mesh.vertex_buffer = std::move(created_vertices);
    mesh.index_buffer = std::move(created_indices);
    return RenderError::none;
  }

  RenderError draw(Diligent::IRenderDevice& device, Diligent::IDeviceContext& context,
                   Diligent::ISwapChain& chain, Diligent::ITextureView& target,
                   const std::span<const SceneBatch> batches) {
    if (failed()) return RenderError::backend_failure;
    if (owner && owner != &device) return RenderError::backend_failure;
    if (meshes.empty()) return RenderError::not_initialized;
    const auto& desc = chain.GetDesc();
    const auto current_format = desc.ColorBufferFormat;
    const auto current_depth_format = desc.DepthBufferFormat;
    auto* depth_view = chain.GetDepthBufferDSV();
    if (current_format == Diligent::TEX_FORMAT_UNKNOWN ||
        current_depth_format == Diligent::TEX_FORMAT_UNKNOWN || !depth_view)
      return RenderError::backend_failure;
    owner = &device;

    for (const SceneBatch& batch : batches) {
      const auto found = meshes.find(batch.mesh_id);
      if (found == meshes.end() || found->second.vertices.empty())
        return RenderError::backend_failure;  // fail closed on unknown geometry
      if (static_cast<std::size_t>(batch.instance_offset) + batch.instance_count >
          instance_matrices.size())
        return RenderError::backend_failure;
    }

    // The instance buffer is created/recreated per frame size (USAGE_DYNAMIC).
    if (!instance_buffer || instance_buffer->GetDesc().Size <
                                instance_matrices.size() * kInstanceStride) {
      Diligent::RefCntAutoPtr<Diligent::IBuffer> created;
      Diligent::BufferDesc inst_desc{};
      inst_desc.Name = "Poko scene instance matrices";
      inst_desc.Size = static_cast<Diligent::Uint64>(instance_matrices.size()) * kInstanceStride;
      inst_desc.BindFlags = Diligent::BIND_VERTEX_BUFFER;
      inst_desc.Usage = Diligent::USAGE_DYNAMIC;
      inst_desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
      device.CreateBuffer(inst_desc, nullptr, &created);
      if (!created || failed()) return RenderError::backend_failure;
      instance_buffer = std::move(created);
    }

    if (!pipeline || format != current_format || depth_format != current_depth_format) {
      Diligent::RefCntAutoPtr<Diligent::IShader> vs, ps;
      Diligent::ShaderCreateInfo shader{};
      shader.Desc.Name = "Poko scene vertex"; shader.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
      shader.ByteCode = vertex.data(); shader.ByteCodeSize = vertex.size() * sizeof(std::uint32_t);
      device.CreateShader(shader, &vs);
      if (!vs || failed()) return RenderError::backend_failure;
      shader.Desc.Name = "Poko scene fragment"; shader.Desc.ShaderType = Diligent::SHADER_TYPE_PIXEL;
      shader.ByteCode = fragment.data(); shader.ByteCodeSize = fragment.size() * sizeof(std::uint32_t);
      device.CreateShader(shader, &ps);
      if (!ps || failed()) return RenderError::backend_failure;
      // Buffer slot 0: per-vertex position+normal. Buffer slot 1: the instance
      // model matrix as four instance-rate vec4 columns.
      static const Diligent::LayoutElement kLayout[] = {
          {"ATTRIB", 0, 0, 3, Diligent::VT_FLOAT32, Diligent::True, 0, kVertexStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_VERTEX, 1},
          {"ATTRIB", 1, 0, 3, Diligent::VT_FLOAT32, Diligent::True, 12, kVertexStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_VERTEX, 1},
          {"IMODEL", 2, 1, 4, Diligent::VT_FLOAT32, Diligent::False, 0, kInstanceStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_INSTANCE, 1},
          {"IMODEL", 3, 1, 4, Diligent::VT_FLOAT32, Diligent::False, 16, kInstanceStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_INSTANCE, 1},
          {"IMODEL", 4, 1, 4, Diligent::VT_FLOAT32, Diligent::False, 32, kInstanceStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_INSTANCE, 1},
          {"IMODEL", 5, 1, 4, Diligent::VT_FLOAT32, Diligent::False, 48, kInstanceStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_INSTANCE, 1}};
      Diligent::GraphicsPipelineStateCreateInfo info{};
      info.PSODesc.Name = "Poko scene pipeline";
      info.GraphicsPipeline.NumRenderTargets = 1;
      info.GraphicsPipeline.RTVFormats[0] = current_format;
      info.GraphicsPipeline.DSVFormat = current_depth_format;
      info.GraphicsPipeline.DepthStencilDesc.DepthEnable = Diligent::True;
      info.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = Diligent::True;
      info.GraphicsPipeline.DepthStencilDesc.DepthFunc = Diligent::COMPARISON_FUNC_LESS;
      info.GraphicsPipeline.RasterizerDesc.CullMode = Diligent::CULL_MODE_BACK;
      info.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = Diligent::True;
      info.GraphicsPipeline.PrimitiveTopology = Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
      info.GraphicsPipeline.InputLayout = Diligent::InputLayoutDesc{kLayout, 6};
      info.pVS = vs; info.pPS = ps;
      Diligent::RefCntAutoPtr<Diligent::IPipelineState> created;
      device.CreateGraphicsPipelineState(info, &created);
      if (!created || failed()) return RenderError::backend_failure;
      Diligent::RefCntAutoPtr<Diligent::IBuffer> created_camera, created_light;
      Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> created_binding;
      Diligent::BufferDesc cam_desc{};
      cam_desc.Name = "Poko camera";
      cam_desc.Size = sizeof(float) * 16;
      cam_desc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
      cam_desc.Usage = Diligent::USAGE_DYNAMIC;
      cam_desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
      device.CreateBuffer(cam_desc, nullptr, &created_camera);
      if (!created_camera || failed()) return RenderError::backend_failure;
      auto* variable = created->GetStaticVariableByName(Diligent::SHADER_TYPE_VERTEX, "Camera");
      if (!variable || failed()) return RenderError::backend_failure;
      variable->Set(created_camera);
      if (failed()) return RenderError::backend_failure;
      Diligent::BufferDesc light_desc{};
      light_desc.Name = "Poko directional light";
      light_desc.Size = sizeof(float) * 4;
      light_desc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
      light_desc.Usage = Diligent::USAGE_DYNAMIC;
      light_desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
      device.CreateBuffer(light_desc, nullptr, &created_light);
      if (!created_light || failed()) return RenderError::backend_failure;
      auto* light_var = created->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "DirectionalLight");
      if (!light_var || failed()) return RenderError::backend_failure;
      light_var->Set(created_light);
      if (failed()) return RenderError::backend_failure;
      created->CreateShaderResourceBinding(&created_binding, true);
      if (!created_binding || failed()) return RenderError::backend_failure;
      pipeline = std::move(created);
      camera_buffer = std::move(created_camera);
      light_buffer = std::move(created_light);
      binding = std::move(created_binding);
      format = current_format; depth_format = current_depth_format;
    }

    auto* view = &target;
    context.SetRenderTargets(1, &view, depth_view, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    if (failed()) return RenderError::backend_failure;
    constexpr float background[4] = {0.035f, 0.12f, 0.28f, 1.f};
    context.ClearRenderTarget(view, background, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    if (failed()) return RenderError::backend_failure;
    context.ClearDepthStencil(depth_view, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0,
                              Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    if (failed()) return RenderError::backend_failure;
    void* mapped = nullptr;
    context.MapBuffer(camera_buffer, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD, mapped);
    if (!mapped) return RenderError::backend_failure;
    if (!failed()) std::memcpy(mapped, view_proj.data(), sizeof(view_proj));
    context.UnmapBuffer(camera_buffer, Diligent::MAP_WRITE);
    if (failed()) return RenderError::backend_failure;
    mapped = nullptr;
    context.MapBuffer(light_buffer, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD, mapped);
    if (!mapped) return RenderError::backend_failure;
    if (!failed()) std::memcpy(mapped, light.data().data(), sizeof(float) * 4);
    context.UnmapBuffer(light_buffer, Diligent::MAP_WRITE);
    if (failed()) return RenderError::backend_failure;
    if (!instance_matrices.empty()) {
      mapped = nullptr;
      context.MapBuffer(instance_buffer, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD, mapped);
      if (!mapped) return RenderError::backend_failure;
      if (!failed())
        std::memcpy(mapped, instance_matrices.data(),
                    instance_matrices.size() * kInstanceStride);
      context.UnmapBuffer(instance_buffer, Diligent::MAP_WRITE);
      if (failed()) return RenderError::backend_failure;
    }
    context.CommitShaderResources(binding, Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    if (failed()) return RenderError::backend_failure;
    context.SetPipelineState(pipeline);
    if (failed()) return RenderError::backend_failure;

    for (const SceneBatch& batch : batches) {
      MeshData& mesh = meshes.find(batch.mesh_id)->second;
      if (!mesh.vertex_buffer) {
        if (const auto uploaded = upload_mesh(device, mesh); uploaded != RenderError::none)
          return uploaded;
      }
      if (failed()) return RenderError::backend_failure;
      Diligent::IBuffer* bound[2] = {mesh.vertex_buffer, instance_buffer};
      const Diligent::Uint64 offsets[2] = {0, static_cast<Diligent::Uint64>(batch.instance_offset) * kInstanceStride};
      context.SetVertexBuffers(0, 2, bound, offsets,
                               Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      if (failed()) return RenderError::backend_failure;
      context.SetIndexBuffer(mesh.index_buffer, 0,
                             Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      if (failed()) return RenderError::backend_failure;
      Diligent::DrawIndexedAttribs draw{};
      draw.NumIndices = static_cast<Diligent::Uint32>(mesh.indices.size());
      draw.NumInstances = batch.instance_count;
      draw.IndexType = Diligent::VT_UINT32;
      draw.Flags = Diligent::DRAW_FLAG_VERIFY_ALL;
      context.DrawIndexed(draw);
      if (failed()) return RenderError::backend_failure;
    }
    return RenderError::none;
  }
};

VulkanScenePass::VulkanScenePass(const std::string& vs, const std::string& fs,
                                 VulkanDiagnostics& d)
    : impl_(std::make_unique<Impl>(vs, fs, d)) {}
VulkanScenePass::~VulkanScenePass() = default;

bool VulkanScenePass::set_light_direction(float x, float y, float z) noexcept {
  return impl_->light.set_direction(x, y, z);
}
void VulkanScenePass::set_view_proj(const float* mat16) noexcept {
  if (!mat16) return;
  std::memcpy(impl_->view_proj.data(), mat16, sizeof(impl_->view_proj));
}
void VulkanScenePass::set_mesh(std::uint32_t mesh_id, const MeshVertex* vertices,
                               std::size_t vertex_count, const std::uint32_t* indices,
                               std::size_t index_count) {
  // Same validation rules as VulkanMeshPass::set_mesh: counts before reads,
  // indices in range, and a failed validation clears the mesh.
  bool valid = vertices && indices && vertex_count && index_count &&
      index_count <= std::numeric_limits<Diligent::Uint32>::max() &&
      vertex_count <= std::numeric_limits<std::size_t>::max() / sizeof(MeshVertex) &&
      index_count <= std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t);
  if (valid) {
    for (std::size_t i = 0; i < index_count; ++i)
      if (indices[i] >= vertex_count) { valid = false; break; }
  }
  VulkanScenePass::Impl::MeshData mesh;
  if (valid) {
    mesh.vertices.assign(vertices, vertices + vertex_count);
    mesh.indices.assign(indices, indices + index_count);
  }
  // Replace or insert; the retired buffers release with the assignment.
  // Allocation may throw before any state changes.
  auto& entry = impl_->meshes[mesh_id];
  entry = std::move(mesh);
  entry.vertex_buffer = Diligent::RefCntAutoPtr<Diligent::IBuffer>();
  entry.index_buffer = Diligent::RefCntAutoPtr<Diligent::IBuffer>();
}
void VulkanScenePass::set_instances(const std::array<float, 16>* matrices, std::size_t count) {
  auto& impl = *impl_;
  if (matrices && count) {
    impl.instance_matrices.assign(matrices, matrices + count);
  } else {
    impl.instance_matrices.clear();
  }
}

RenderError VulkanScenePass::draw_and_present(VulkanClearRenderer& renderer,
                                              std::span<const SceneBatch> batches) noexcept {
  struct Call { Impl* impl; const std::span<const SceneBatch>* batches; } call{impl_.get(), &batches};
  return renderer.draw_and_present([](Diligent::IRenderDevice& device, Diligent::IDeviceContext& context,
                                      Diligent::ISwapChain& chain, Diligent::ITextureView& target, void* user) {
    auto* c = static_cast<Call*>(user);
    return c->impl->draw(device, context, chain, target, *c->batches);
  }, &call);
}

}  // namespace poko::rhi
