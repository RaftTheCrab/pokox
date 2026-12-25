// P4 D4: instanced multi-mesh scene pass. Mirrors vulkan_mesh_pass.cpp —
// immutable per-mesh vertex/index buffers, a dynamic instance matrix buffer,
// one pipeline — extended with a per-instance model matrix attribute (four
// instance-rate vec4s on buffer slot 1) and one DrawIndexedInstanced per batch.
#include "poko/rhi/device/vulkan_scene_pass.hpp"
#include "poko/rhi/debug/vulkan_diagnostics.hpp"
#include "poko/rhi/shadow_camera.hpp"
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
#include <vector>

namespace poko::rhi {
namespace {
constexpr Diligent::Uint32 kVertexStride = sizeof(MeshVertex);     // 32
constexpr Diligent::Uint32 kInstanceStride = sizeof(float) * 16;   // 64

bool scene_format_is_block(SceneTextureFormat format) noexcept {
  return format == SceneTextureFormat::bc7_unorm || format == SceneTextureFormat::bc7_srgb;
}
Diligent::TEXTURE_FORMAT scene_texture_format(SceneTextureFormat format) noexcept {
  switch (format) {
    case SceneTextureFormat::rgba8_unorm: return Diligent::TEX_FORMAT_RGBA8_UNORM;
    case SceneTextureFormat::rgba8_srgb: return Diligent::TEX_FORMAT_RGBA8_UNORM_SRGB;
    case SceneTextureFormat::bc7_unorm: return Diligent::TEX_FORMAT_BC7_UNORM;
    case SceneTextureFormat::bc7_srgb: return Diligent::TEX_FORMAT_BC7_UNORM_SRGB;
  }
  return Diligent::TEX_FORMAT_UNKNOWN;
}
// Rows of texels (rgba8) or block rows (BC7) for one mip level.
std::uint32_t scene_texture_rows(SceneTextureFormat format, std::uint32_t height) noexcept {
  return scene_format_is_block(format) ? (height + 3) / 4 : height;
}
std::uint64_t scene_texture_min_pitch(SceneTextureFormat format, std::uint32_t width) noexcept {
  return scene_format_is_block(format) ? static_cast<std::uint64_t>(width + 3) / 4 * 16
                                       : static_cast<std::uint64_t>(width) * 4;
}
bool valid_scene_texture(const SceneTextureDesc& texture) noexcept {
  if (texture.mips.empty()) return false;
  for (const SceneTextureMip& mip : texture.mips) {
    if (!mip.data || mip.width == 0 || mip.height == 0) return false;
    if (mip.row_pitch_bytes < scene_texture_min_pitch(texture.format, mip.width)) return false;
    if (mip.size < static_cast<std::uint64_t>(mip.row_pitch_bytes) *
                       scene_texture_rows(texture.format, mip.height))
      return false;
  }
  return true;
}
}  // namespace

struct VulkanScenePass::Impl {
  std::vector<std::uint32_t> vertex, fragment;
  VulkanDiagnostics& diagnostics;
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> pipeline;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> camera_buffer, light_buffer;
  Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> binding;
  SceneLightSet lights;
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

  // R2: owned copy of the last accepted set_texture() request and the GPU
  // objects it becomes on the next draw. The 1x1 white fallback stays bound
  // until a custom texture is uploaded, and again after clear_texture().
  struct OwnedMip {
    std::uint32_t width = 0, height = 0, row_pitch_bytes = 0;
    std::vector<std::uint8_t> bytes;
  };
  struct OwnedTexture {
    SceneTextureFormat format = SceneTextureFormat::rgba8_unorm;
    std::vector<OwnedMip> mips;
  };
  OwnedTexture pending_texture;
  bool has_custom_texture = false;
  bool texture_dirty = false;
  Diligent::RefCntAutoPtr<Diligent::ISampler> base_color_sampler;
  Diligent::RefCntAutoPtr<Diligent::ITexture> white_texture, custom_texture;
  Diligent::RefCntAutoPtr<Diligent::ITextureView> white_view, custom_view;

  // R4: directional shadow map (depth-only pass from the first light).
  static constexpr Diligent::TEXTURE_FORMAT kShadowFormat = Diligent::TEX_FORMAT_D32_FLOAT;
  Diligent::RefCntAutoPtr<Diligent::ISampler> shadow_sampler;
  Diligent::RefCntAutoPtr<Diligent::ITexture> shadow_texture;
  Diligent::RefCntAutoPtr<Diligent::ITextureView> shadow_dsv, shadow_srv;
  Diligent::RefCntAutoPtr<Diligent::IPipelineState> shadow_pipeline;
  Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> shadow_binding;
  Diligent::RefCntAutoPtr<Diligent::IBuffer> shadow_camera_buffer, shadow_data_buffer;
  std::array<float, 16> shadow_view_proj{1.f,0.f,0.f,0.f, 0.f,1.f,0.f,0.f,
                                         0.f,0.f,1.f,0.f, 0.f,0.f,0.f,1.f};
  bool shadow_enabled = false;

  Impl(const std::string& vs, const std::string& fs, VulkanDiagnostics& d)
      : vertex(detail::read_spirv(vs)), fragment(detail::read_spirv(fs)), diagnostics(d) {}

  bool failed() const noexcept { return diagnostics.messages().errors != 0; }

  // Creates the shared wrap sampler and the 1x1 opaque white fallback.
  RenderError ensure_texture_resources(Diligent::IRenderDevice& device) {
    if (!base_color_sampler) {
      Diligent::SamplerDesc desc{};
      desc.MinFilter = Diligent::FILTER_TYPE_LINEAR;
      desc.MagFilter = Diligent::FILTER_TYPE_LINEAR;
      desc.MipFilter = Diligent::FILTER_TYPE_LINEAR;
      desc.AddressU = Diligent::TEXTURE_ADDRESS_WRAP;
      desc.AddressV = Diligent::TEXTURE_ADDRESS_WRAP;
      desc.AddressW = Diligent::TEXTURE_ADDRESS_WRAP;
      Diligent::RefCntAutoPtr<Diligent::ISampler> created;
      device.CreateSampler(desc, &created);
      if (!created || failed()) return RenderError::backend_failure;
      base_color_sampler = std::move(created);
    }
    if (!white_texture) {
      static constexpr std::uint8_t kWhite[4] = {255, 255, 255, 255};
      Diligent::TextureDesc desc{};
      desc.Name = "Poko scene default white";
      desc.Type = Diligent::RESOURCE_DIM_TEX_2D;
      desc.Width = 1;
      desc.Height = 1;
      desc.Format = Diligent::TEX_FORMAT_RGBA8_UNORM;
      desc.MipLevels = 1;
      desc.ArraySize = 1;
      desc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
      desc.Usage = Diligent::USAGE_IMMUTABLE;
      Diligent::TextureSubResData sub{};
      sub.pData = kWhite;
      sub.Stride = 4;
      Diligent::TextureData initial{&sub, 1};
      Diligent::RefCntAutoPtr<Diligent::ITexture> tex;
      device.CreateTexture(desc, &initial, &tex);
      if (!tex || failed()) return RenderError::backend_failure;
      Diligent::TextureViewDesc view_desc{};
      view_desc.ViewType = Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
      Diligent::RefCntAutoPtr<Diligent::ITextureView> view;
      tex->CreateView(view_desc, &view);
      if (!view || failed()) return RenderError::backend_failure;
      view->SetSampler(base_color_sampler);
      white_texture = std::move(tex);
      white_view = std::move(view);
    }
    return RenderError::none;
  }

  // Uploads pending_texture as an immutable mipmapped texture + SRV.
  RenderError upload_custom_texture(Diligent::IRenderDevice& device) {
    const OwnedTexture& owned = pending_texture;
    if (owned.mips.empty()) return RenderError::backend_failure;
    Diligent::TextureDesc desc{};
    desc.Name = "Poko scene base colour";
    desc.Type = Diligent::RESOURCE_DIM_TEX_2D;
    desc.Width = owned.mips[0].width;
    desc.Height = owned.mips[0].height;
    desc.Format = scene_texture_format(owned.format);
    desc.MipLevels = static_cast<Diligent::Uint32>(owned.mips.size());
    desc.ArraySize = 1;
    desc.BindFlags = Diligent::BIND_SHADER_RESOURCE;
    desc.Usage = Diligent::USAGE_IMMUTABLE;
    std::vector<Diligent::TextureSubResData> subs(owned.mips.size());
    for (std::size_t i = 0; i < owned.mips.size(); ++i) {
      subs[i].pData = owned.mips[i].bytes.data();
      subs[i].Stride = owned.mips[i].row_pitch_bytes;
    }
    Diligent::TextureData initial{subs.data(), static_cast<Diligent::Uint32>(subs.size())};
    Diligent::RefCntAutoPtr<Diligent::ITexture> tex;
    device.CreateTexture(desc, &initial, &tex);
    if (!tex || failed()) return RenderError::backend_failure;
    Diligent::TextureViewDesc view_desc{};
    view_desc.ViewType = Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
    Diligent::RefCntAutoPtr<Diligent::ITextureView> view;
    tex->CreateView(view_desc, &view);
    if (!view || failed()) return RenderError::backend_failure;
    view->SetSampler(base_color_sampler);
    custom_texture = std::move(tex);
    custom_view = std::move(view);
    return RenderError::none;
  }

  // R4: creates the shadow map depth target, its clamp sampler, and the
  // depth-only pipeline that reuses the scene vertex shader with a light-space
  // Camera matrix.
  RenderError ensure_shadow_resources(Diligent::IRenderDevice& device) {
    if (shadow_texture) return RenderError::none;
    Diligent::SamplerDesc samp{};
    samp.MinFilter = Diligent::FILTER_TYPE_POINT;
    samp.MagFilter = Diligent::FILTER_TYPE_POINT;
    samp.MipFilter = Diligent::FILTER_TYPE_POINT;
    samp.AddressU = Diligent::TEXTURE_ADDRESS_CLAMP;
    samp.AddressV = Diligent::TEXTURE_ADDRESS_CLAMP;
    samp.AddressW = Diligent::TEXTURE_ADDRESS_CLAMP;
    device.CreateSampler(samp, &shadow_sampler);
    if (!shadow_sampler || failed()) return RenderError::backend_failure;
    Diligent::TextureDesc desc{};
    desc.Name = "Poko shadow map";
    desc.Type = Diligent::RESOURCE_DIM_TEX_2D;
    desc.Width = kShadowMapSize;
    desc.Height = kShadowMapSize;
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = kShadowFormat;
    desc.BindFlags = Diligent::BIND_DEPTH_STENCIL | Diligent::BIND_SHADER_RESOURCE;
    desc.Usage = Diligent::USAGE_DEFAULT;
    Diligent::RefCntAutoPtr<Diligent::ITexture> tex;
    device.CreateTexture(desc, nullptr, &tex);
    if (!tex || failed()) return RenderError::backend_failure;
    Diligent::TextureViewDesc dsv_desc{};
    dsv_desc.ViewType = Diligent::TEXTURE_VIEW_DEPTH_STENCIL;
    Diligent::TextureViewDesc srv_desc{};
    srv_desc.ViewType = Diligent::TEXTURE_VIEW_SHADER_RESOURCE;
    Diligent::RefCntAutoPtr<Diligent::ITextureView> dsv, srv;
    tex->CreateView(dsv_desc, &dsv);
    tex->CreateView(srv_desc, &srv);
    if (!dsv || !srv || failed()) return RenderError::backend_failure;
    srv->SetSampler(shadow_sampler);
    Diligent::RefCntAutoPtr<Diligent::IShader> vs;
    Diligent::ShaderCreateInfo shader{};
    shader.Desc.Name = "Poko shadow vertex";
    shader.Desc.ShaderType = Diligent::SHADER_TYPE_VERTEX;
    shader.ByteCode = vertex.data();
    shader.ByteCodeSize = vertex.size() * sizeof(std::uint32_t);
    device.CreateShader(shader, &vs);
    if (!vs || failed()) return RenderError::backend_failure;
    static const Diligent::LayoutElement kShadowLayout[] = {
        {"ATTRIB", 0, 0, 3, Diligent::VT_FLOAT32, Diligent::True, 0, kVertexStride,
         Diligent::INPUT_ELEMENT_FREQUENCY_PER_VERTEX, 1},
        {"ATTRIB", 1, 0, 3, Diligent::VT_FLOAT32, Diligent::True, 12, kVertexStride,
         Diligent::INPUT_ELEMENT_FREQUENCY_PER_VERTEX, 1},
        {"ATTRIB", 6, 0, 2, Diligent::VT_FLOAT32, Diligent::True, 24, kVertexStride,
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
    info.PSODesc.Name = "Poko scene shadow pipeline";
    info.PSODesc.PipelineType = Diligent::PIPELINE_TYPE_GRAPHICS;
    info.GraphicsPipeline.NumRenderTargets = 0;
    info.GraphicsPipeline.DSVFormat = kShadowFormat;
    info.GraphicsPipeline.DepthStencilDesc.DepthEnable = Diligent::True;
    info.GraphicsPipeline.DepthStencilDesc.DepthWriteEnable = Diligent::True;
    info.GraphicsPipeline.DepthStencilDesc.DepthFunc = Diligent::COMPARISON_FUNC_LESS;
    info.GraphicsPipeline.RasterizerDesc.CullMode = Diligent::CULL_MODE_BACK;
    info.GraphicsPipeline.RasterizerDesc.FrontCounterClockwise = Diligent::True;
    info.GraphicsPipeline.PrimitiveTopology = Diligent::PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
    info.GraphicsPipeline.InputLayout = Diligent::InputLayoutDesc{kShadowLayout, 7};
    info.pVS = vs;
    info.pPS = nullptr;
    Diligent::RefCntAutoPtr<Diligent::IPipelineState> created;
    device.CreateGraphicsPipelineState(info, &created);
    if (!created || failed()) return RenderError::backend_failure;
    Diligent::BufferDesc cam_desc{};
    cam_desc.Name = "Poko shadow camera";
    cam_desc.Size = sizeof(float) * 16;
    cam_desc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
    cam_desc.Usage = Diligent::USAGE_DYNAMIC;
    cam_desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
    Diligent::RefCntAutoPtr<Diligent::IBuffer> cam;
    device.CreateBuffer(cam_desc, nullptr, &cam);
    if (!cam || failed()) return RenderError::backend_failure;
    auto* var = created->GetStaticVariableByName(Diligent::SHADER_TYPE_VERTEX, "Camera");
    if (!var || failed()) return RenderError::backend_failure;
    var->Set(cam);
    if (failed()) return RenderError::backend_failure;
    Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> sb;
    created->CreateShaderResourceBinding(&sb, true);
    if (!sb || failed()) return RenderError::backend_failure;
    shadow_texture = std::move(tex);
    shadow_dsv = std::move(dsv);
    shadow_srv = std::move(srv);
    shadow_pipeline = std::move(created);
    shadow_camera_buffer = std::move(cam);
    shadow_binding = std::move(sb);
    return RenderError::none;
  }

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
    if (const RenderError textures = ensure_texture_resources(device);
        textures != RenderError::none)
      return textures;
    if (const RenderError shadows = ensure_shadow_resources(device);
        shadows != RenderError::none)
      return shadows;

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
      // Buffer slot 0: per-vertex position+normal+uv (uv sits at location 6 so
      // the instance columns keep locations 2-5). Buffer slot 1: the instance
      // model matrix as four instance-rate vec4 columns.
      static const Diligent::LayoutElement kLayout[] = {
          {"ATTRIB", 0, 0, 3, Diligent::VT_FLOAT32, Diligent::True, 0, kVertexStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_VERTEX, 1},
          {"ATTRIB", 1, 0, 3, Diligent::VT_FLOAT32, Diligent::True, 12, kVertexStride,
           Diligent::INPUT_ELEMENT_FREQUENCY_PER_VERTEX, 1},
          {"ATTRIB", 6, 0, 2, Diligent::VT_FLOAT32, Diligent::True, 24, kVertexStride,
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
      info.GraphicsPipeline.InputLayout = Diligent::InputLayoutDesc{kLayout, 7};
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
      light_desc.Name = "Poko scene light set";
      light_desc.Size = sizeof(float) * kSceneLightSetFloats;
      light_desc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
      light_desc.Usage = Diligent::USAGE_DYNAMIC;
      light_desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
      device.CreateBuffer(light_desc, nullptr, &created_light);
      if (!created_light || failed()) return RenderError::backend_failure;
      auto* light_var = created->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "LightSet");
      if (!light_var || failed()) return RenderError::backend_failure;
      light_var->Set(created_light);
      if (failed()) return RenderError::backend_failure;
      auto* base_color_var = created->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "BaseColorTex");
      if (!base_color_var || failed()) return RenderError::backend_failure;
      base_color_var->Set(white_view);
      if (failed()) return RenderError::backend_failure;
      auto* shadow_map_var = created->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "ShadowMap");
      if (!shadow_map_var || failed()) return RenderError::backend_failure;
      shadow_map_var->Set(shadow_srv);
      if (failed()) return RenderError::backend_failure;
      Diligent::BufferDesc shadow_data_desc{};
      shadow_data_desc.Name = "Poko shadow data";
      shadow_data_desc.Size = sizeof(float) * 20;
      shadow_data_desc.BindFlags = Diligent::BIND_UNIFORM_BUFFER;
      shadow_data_desc.Usage = Diligent::USAGE_DYNAMIC;
      shadow_data_desc.CPUAccessFlags = Diligent::CPU_ACCESS_WRITE;
      Diligent::RefCntAutoPtr<Diligent::IBuffer> created_shadow_data;
      device.CreateBuffer(shadow_data_desc, nullptr, &created_shadow_data);
      if (!created_shadow_data || failed()) return RenderError::backend_failure;
      auto* shadow_data_var = created->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "ShadowData");
      if (!shadow_data_var || failed()) return RenderError::backend_failure;
      shadow_data_var->Set(created_shadow_data);
      if (failed()) return RenderError::backend_failure;
      created->CreateShaderResourceBinding(&created_binding, true);
      if (!created_binding || failed()) return RenderError::backend_failure;
      pipeline = std::move(created);
      camera_buffer = std::move(created_camera);
      light_buffer = std::move(created_light);
      shadow_data_buffer = std::move(created_shadow_data);
      binding = std::move(created_binding);
      format = current_format; depth_format = current_depth_format;
    }

    if (!instance_matrices.empty()) {
      void* mapped = nullptr;
      context.MapBuffer(instance_buffer, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD, mapped);
      if (!mapped) return RenderError::backend_failure;
      if (!failed())
        std::memcpy(mapped, instance_matrices.data(),
                    instance_matrices.size() * kInstanceStride);
      context.UnmapBuffer(instance_buffer, Diligent::MAP_WRITE);
      if (failed()) return RenderError::backend_failure;
    }
    // R4: depth-only shadow pass from the first light before the main targets.
    if (shadow_enabled) {
      for (const SceneBatch& batch : batches) {
        MeshData& mesh = meshes.find(batch.mesh_id)->second;
        if (!mesh.vertex_buffer) {
          if (const auto uploaded = upload_mesh(device, mesh); uploaded != RenderError::none)
            return uploaded;
        }
      }
      void* shadow_mapped = nullptr;
      context.MapBuffer(shadow_camera_buffer, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD,
                        shadow_mapped);
      if (!shadow_mapped) return RenderError::backend_failure;
      if (!failed())
        std::memcpy(shadow_mapped, shadow_view_proj.data(), sizeof(shadow_view_proj));
      context.UnmapBuffer(shadow_camera_buffer, Diligent::MAP_WRITE);
      if (failed()) return RenderError::backend_failure;
      context.SetRenderTargets(0, nullptr, shadow_dsv,
                               Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      if (failed()) return RenderError::backend_failure;
      context.ClearDepthStencil(shadow_dsv, Diligent::CLEAR_DEPTH_FLAG, 1.0f, 0,
                                Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      if (failed()) return RenderError::backend_failure;
      context.SetPipelineState(shadow_pipeline);
      if (failed()) return RenderError::backend_failure;
      context.CommitShaderResources(shadow_binding,
                                    Diligent::RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
      if (failed()) return RenderError::backend_failure;
      for (const SceneBatch& batch : batches) {
        MeshData& mesh = meshes.find(batch.mesh_id)->second;
        Diligent::IBuffer* bound[2] = {mesh.vertex_buffer, instance_buffer};
        const Diligent::Uint64 offsets[2] = {
            0, static_cast<Diligent::Uint64>(batch.instance_offset) * kInstanceStride};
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
    if (!failed()) {
      const auto payload = lights.data();
      std::memcpy(mapped, payload.data(), sizeof(float) * kSceneLightSetFloats);
    }
    context.UnmapBuffer(light_buffer, Diligent::MAP_WRITE);
    if (failed()) return RenderError::backend_failure;
    mapped = nullptr;
    context.MapBuffer(shadow_data_buffer, Diligent::MAP_WRITE, Diligent::MAP_FLAG_DISCARD,
                      mapped);
    if (!mapped) return RenderError::backend_failure;
    if (!failed()) {
      float shadow_data[20] = {};
      std::memcpy(shadow_data, shadow_view_proj.data(), sizeof(shadow_view_proj));
      shadow_data[16] = shadow_enabled ? 1.0f : 0.0f;
      shadow_data[17] = 1.0f / static_cast<float>(kShadowMapSize);
      shadow_data[18] = 0.0015f;
      shadow_data[19] = 0.0f;
      std::memcpy(mapped, shadow_data, sizeof(shadow_data));
    }
    context.UnmapBuffer(shadow_data_buffer, Diligent::MAP_WRITE);
    if (failed()) return RenderError::backend_failure;
    if (texture_dirty) {
      Diligent::ITextureView* wanted = white_view;
      const bool upload = has_custom_texture;
      if (upload) {
        if (const RenderError uploaded = upload_custom_texture(device);
            uploaded != RenderError::none)
          return uploaded;
        wanted = custom_view;
      }
      auto* base_color_var = pipeline->GetStaticVariableByName(Diligent::SHADER_TYPE_PIXEL, "BaseColorTex");
      if (!base_color_var || failed()) return RenderError::backend_failure;
      base_color_var->Set(wanted);
      if (failed()) return RenderError::backend_failure;
      Diligent::RefCntAutoPtr<Diligent::IShaderResourceBinding> rebound;
      pipeline->CreateShaderResourceBinding(&rebound, true);
      if (!rebound || failed()) return RenderError::backend_failure;
      binding = std::move(rebound);
      if (!upload) {
        custom_texture.Release();
        custom_view.Release();
      }
      texture_dirty = false;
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
  return impl_->lights.set_direction(0, x, y, z);
}

bool VulkanScenePass::set_lights(std::span<const SceneLight> lights, float ambient) noexcept {
  return impl_->lights.set(lights, ambient);
}

bool VulkanScenePass::set_shadow(float dx, float dy, float dz, float cx, float cy, float cz,
                                 float radius) noexcept {
  std::array<float, 16> camera{};
  if (!compute_shadow_camera(dx, dy, dz, cx, cy, cz, radius, camera)) return false;
  impl_->shadow_view_proj = camera;
  impl_->shadow_enabled = true;
  return true;
}

void VulkanScenePass::clear_shadow() noexcept { impl_->shadow_enabled = false; }

bool VulkanScenePass::set_texture(const SceneTextureDesc& texture) noexcept {
  if (!valid_scene_texture(texture)) return false;
  try {
    auto& impl = *impl_;
    Impl::OwnedTexture owned;
    owned.format = texture.format;
    owned.mips.reserve(texture.mips.size());
    for (const SceneTextureMip& mip : texture.mips) {
      Impl::OwnedMip copy;
      copy.width = mip.width;
      copy.height = mip.height;
      copy.row_pitch_bytes = mip.row_pitch_bytes;
      const std::size_t bytes = static_cast<std::size_t>(mip.row_pitch_bytes) *
                                scene_texture_rows(texture.format, mip.height);
      copy.bytes.assign(mip.data, mip.data + bytes);
      owned.mips.push_back(std::move(copy));
    }
    impl.pending_texture = std::move(owned);
    impl.has_custom_texture = true;
    impl.texture_dirty = true;
    return true;
  } catch (...) {
    return false;
  }
}

void VulkanScenePass::clear_texture() noexcept {
  impl_->has_custom_texture = false;
  impl_->texture_dirty = true;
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
