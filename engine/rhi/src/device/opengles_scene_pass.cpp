#include "poko/rhi/device/opengles_scene_pass.hpp"
#if defined(__ANDROID__)
#include "poko/rhi/gl_clip.hpp"
#include "poko/rhi/shadow_camera.hpp"
#include <GLES3/gl3.h>
#include <cstddef>
#include <cstring>
#include <limits>
#include <new>
#include <unordered_map>
#include <utility>
#include <vector>

namespace poko::rhi {
namespace {
// R4: same constants as VulkanScenePass's shadow pipeline.
constexpr float kShadowBias = 0.0015f;
constexpr std::size_t kVertexStride = sizeof(MeshVertex);
constexpr std::size_t kInstanceStride = sizeof(float) * 16;
// GLSL ES 3.00 mirrors of engine/render/shaders/scene_mesh.{vert,frag}: the
// shading (half-Lambert-free max(N.L,0), ambient, texture), normal matrix,
// and 3x3 PCF with the 0.05 normal offset and bias are the same math; the
// only difference is the depth range (proj.z is GL [-1, 1], converted to the
// stored [0, 1] depth before comparison).
constexpr const char* kSceneVertexSource = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 iModelCol0;
layout(location = 3) in vec4 iModelCol1;
layout(location = 4) in vec4 iModelCol2;
layout(location = 5) in vec4 iModelCol3;
layout(location = 6) in vec2 aUV;
uniform mat4 uViewProj;
out vec3 vNormal;
out vec2 vUV;
out vec3 vWorldPos;
void main() {
  mat4 model = mat4(iModelCol0, iModelCol1, iModelCol2, iModelCol3);
  vec4 world = model * vec4(aPos, 1.0);
  gl_Position = uViewProj * world;
  mat3 basis = mat3(model);
  float det = determinant(basis);
  mat3 normal_matrix = abs(det) > 1e-12 ? transpose(inverse(basis)) : mat3(1.0);
  vNormal = normal_matrix * aNormal;
  vUV = aUV;
  vWorldPos = world.xyz;
}
)GLSL";
constexpr const char* kSceneFragmentSource = R"GLSL(#version 300 es
precision highp float;
uniform highp sampler2D BaseColorTex;
uniform highp sampler2D ShadowMap;
uniform vec4 uAmbientAndCount;
uniform vec4 uLightDirs[4];
uniform vec4 uLightColors[4];
uniform mat4 uShadowViewProj;
uniform vec4 uShadowParams;
in vec3 vNormal;
in vec2 vUV;
in vec3 vWorldPos;
out vec4 out_color;
float shadow_visibility(vec3 normal) {
  if (uShadowParams.x < 0.5) return 1.0;
  vec4 clip = uShadowViewProj * vec4(vWorldPos + normal * 0.05, 1.0);
  vec3 proj = clip.xyz / clip.w;
  float depth = proj.z * 0.5 + 0.5;
  vec2 uv = proj.xy * 0.5 + 0.5;
  if (depth <= 0.0 || depth >= 1.0 || uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0)
    return 1.0;
  float bias = uShadowParams.z;
  float sum = 0.0;
  for (int y = -1; y <= 1; ++y) {
    for (int x = -1; x <= 1; ++x) {
      float stored = texture(ShadowMap, uv + vec2(float(x), float(y)) * uShadowParams.y).r;
      sum += depth - bias <= stored ? 1.0 : 0.0;
    }
  }
  return sum / 9.0;
}
void main() {
  float scale = max(max(abs(vNormal.x), abs(vNormal.y)), abs(vNormal.z));
  vec3 normal = scale > 0.0 ? normalize(vNormal / scale) : vec3(0.0);
  float visibility = shadow_visibility(normal);
  vec3 lit = uAmbientAndCount.rgb;
  int count = int(uAmbientAndCount.w + 0.5);
  for (int i = 0; i < 4; ++i) {
    if (i >= count) break;
    float diffuse = max(dot(normal, uLightDirs[i].xyz), 0.0);
    if (i == 0) diffuse *= visibility;
    lit += uLightColors[i].rgb * diffuse;
  }
  vec3 albedo = texture(BaseColorTex, vUV).rgb;
  out_color = vec4(lit * albedo, 1.0);
}
)GLSL";
constexpr const char* kDepthVertexSource = R"GLSL(#version 300 es
precision highp float;
layout(location = 0) in vec3 aPos;
layout(location = 2) in vec4 iModelCol0;
layout(location = 3) in vec4 iModelCol1;
layout(location = 4) in vec4 iModelCol2;
layout(location = 5) in vec4 iModelCol3;
uniform mat4 uShadowViewProj;
void main() {
  mat4 model = mat4(iModelCol0, iModelCol1, iModelCol2, iModelCol3);
  gl_Position = uShadowViewProj * model * vec4(aPos, 1.0);
}
)GLSL";
constexpr const char* kDepthFragmentSource = R"GLSL(#version 300 es
precision highp float;
void main() {}
)GLSL";

std::array<float, 16> identity_matrix() noexcept {
  std::array<float, 16> out{};
  out[0] = out[5] = out[10] = out[15] = 1.0f;
  return out;
}

void drain_gl_errors() noexcept {
  for (int i = 0; i < 16 && glGetError() != GL_NO_ERROR; ++i) {}
}

GLuint compile_shader(GLenum type, const char* source, std::string& log) {
  const GLuint shader = glCreateShader(type);
  if (!shader) {
    log += "glCreateShader failed; ";
    return 0;
  }
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint ok = GL_FALSE;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (ok != GL_TRUE) {
    GLint length = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &length);
    std::string text(length > 0 ? static_cast<std::size_t>(length) : 0, '\0');
    if (length > 0) glGetShaderInfoLog(shader, length, nullptr, text.data());
    log += (type == GL_VERTEX_SHADER ? "vertex: " : "fragment: ") + text + "; ";
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

GLuint build_program(const char* vs_source, const char* fs_source, std::string& log) {
  const GLuint vs = compile_shader(GL_VERTEX_SHADER, vs_source, log);
  if (!vs) return 0;
  const GLuint fs = compile_shader(GL_FRAGMENT_SHADER, fs_source, log);
  if (!fs) {
    glDeleteShader(vs);
    return 0;
  }
  const GLuint program = glCreateProgram();
  if (!program) {
    glDeleteShader(vs);
    glDeleteShader(fs);
    log += "glCreateProgram failed; ";
    return 0;
  }
  glAttachShader(program, vs);
  glAttachShader(program, fs);
  glLinkProgram(program);
  glDeleteShader(vs);
  glDeleteShader(fs);
  GLint ok = GL_FALSE;
  glGetProgramiv(program, GL_LINK_STATUS, &ok);
  if (ok != GL_TRUE) {
    GLint length = 0;
    glGetProgramiv(program, GL_INFO_LOG_LENGTH, &length);
    std::string text(length > 0 ? static_cast<std::size_t>(length) : 0, '\0');
    if (length > 0) glGetProgramInfoLog(program, length, nullptr, text.data());
    log += "link: " + text + "; ";
    glDeleteProgram(program);
    return 0;
  }
  return program;
}

// Scene VAO attribute layout: 0 pos, 1 normal, 2..5 instance columns, 6 uv.
// Depth VAO only enables 0 and 2..5 (the depth program ignores normal and uv).
void set_float_attribute(GLuint index, GLint size, GLsizei stride, std::size_t offset) noexcept {
  glEnableVertexAttribArray(index);
  glVertexAttribPointer(index, size, GL_FLOAT, GL_FALSE, stride,
                        reinterpret_cast<const void*>(offset));
}

void bind_mesh_attributes(GLuint vbo, bool surface_attributes) noexcept {
  glBindBuffer(GL_ARRAY_BUFFER, vbo);
  set_float_attribute(0, 3, static_cast<GLsizei>(kVertexStride), offsetof(MeshVertex, position));
  glVertexAttribDivisor(0, 0);
  if (!surface_attributes) return;
  set_float_attribute(1, 3, static_cast<GLsizei>(kVertexStride), offsetof(MeshVertex, normal));
  glVertexAttribDivisor(1, 0);
  set_float_attribute(6, 2, static_cast<GLsizei>(kVertexStride), offsetof(MeshVertex, uv));
  glVertexAttribDivisor(6, 0);
}

void bind_instance_attributes(GLuint instance_vbo, std::size_t base_offset) noexcept {
  glBindBuffer(GL_ARRAY_BUFFER, instance_vbo);
  for (GLuint col = 0; col < 4; ++col) {
    set_float_attribute(2 + col, 4, static_cast<GLsizei>(kInstanceStride),
                        base_offset + col * sizeof(float) * 4);
    glVertexAttribDivisor(2 + col, 1);
  }
}

bool scene_format_is_block(SceneTextureFormat format) noexcept {
  return format == SceneTextureFormat::bc7_unorm || format == SceneTextureFormat::bc7_srgb;
}
bool scene_format_is_srgb(SceneTextureFormat format) noexcept {
  return format == SceneTextureFormat::rgba8_srgb || format == SceneTextureFormat::bc7_srgb;
}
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

struct OpenGLESScenePass::Impl {
  struct GpuMesh {
    GLuint vbo = 0;
    GLuint ibo = 0;
    GLsizei index_count = 0;
  };
  struct CpuMesh {
    std::vector<MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
  };
  struct CpuTexture {
    std::vector<std::vector<std::uint8_t>> levels;
    std::vector<std::uint32_t> widths;
    std::vector<std::uint32_t> heights;
    bool srgb = false;
  };

  bool ready = false;
  std::string error;

  GLuint scene_program = 0, depth_program = 0;
  GLuint scene_vao = 0, depth_vao = 0;
  GLuint instance_vbo = 0;
  GLuint white_texture = 0, texture = 0;
  GLuint shadow_fbo = 0, shadow_texture = 0;
  GLint u_view_proj = -1, u_ambient_count = -1, u_light_dirs = -1, u_light_colors = -1;
  GLint u_shadow_vp = -1, u_shadow_params = -1;
  GLint depth_u_shadow_vp = -1;

  SceneLightSet lights;
  std::array<float, 16> view_proj = identity_matrix();  // Vulkan [0, 1] depth
  bool shadow_enabled = false;
  std::array<float, 16> shadow_view_proj = identity_matrix();  // Vulkan [0, 1]

  std::unordered_map<std::uint32_t, CpuMesh> cpu_meshes;
  std::unordered_map<std::uint32_t, GpuMesh> gpu_meshes;
  bool meshes_dirty = false;
  std::vector<std::array<float, 16>> instances;

  bool has_texture = false;
  bool texture_dirty = false;
  CpuTexture cpu_texture;
};

namespace {
void destroy_gl_objects(OpenGLESScenePass::Impl& impl) noexcept;

void release_gpu_meshes(OpenGLESScenePass::Impl& impl) noexcept {
  for (auto& entry : impl.gpu_meshes) {
    if (entry.second.vbo) glDeleteBuffers(1, &entry.second.vbo);
    if (entry.second.ibo) glDeleteBuffers(1, &entry.second.ibo);
  }
  impl.gpu_meshes.clear();
}
}  // namespace

OpenGLESScenePass::OpenGLESScenePass() noexcept
    : impl_(new (std::nothrow) Impl{}) {}

OpenGLESScenePass::~OpenGLESScenePass() { delete impl_; }

bool OpenGLESScenePass::initialized() const noexcept { return impl_ && impl_->ready; }

const std::string& OpenGLESScenePass::last_error() const noexcept {
  static const std::string empty;
  return impl_ ? impl_->error : empty;
}

RenderError OpenGLESScenePass::initialize() noexcept {
  if (!impl_) return RenderError::backend_failure;
  auto& p = *impl_;
  if (p.ready) return RenderError::none;
  try {
    drain_gl_errors();
    GLint major = 0;
    glGetIntegerv(GL_MAJOR_VERSION, &major);
    if (major < 3) {
      p.error = "OpenGL ES 3.0 or newer is required";
      return RenderError::backend_failure;
    }
    p.error.clear();
    p.scene_program = build_program(kSceneVertexSource, kSceneFragmentSource, p.error);
    if (!p.scene_program) return RenderError::backend_failure;
    p.depth_program = build_program(kDepthVertexSource, kDepthFragmentSource, p.error);
    if (!p.depth_program) {
      destroy_gl_objects(p);
      return RenderError::backend_failure;
    }
    p.u_view_proj = glGetUniformLocation(p.scene_program, "uViewProj");
    p.u_ambient_count = glGetUniformLocation(p.scene_program, "uAmbientAndCount");
    p.u_light_dirs = glGetUniformLocation(p.scene_program, "uLightDirs");
    p.u_light_colors = glGetUniformLocation(p.scene_program, "uLightColors");
    p.u_shadow_vp = glGetUniformLocation(p.scene_program, "uShadowViewProj");
    p.u_shadow_params = glGetUniformLocation(p.scene_program, "uShadowParams");
    p.depth_u_shadow_vp = glGetUniformLocation(p.depth_program, "uShadowViewProj");
    const GLint u_base_color = glGetUniformLocation(p.scene_program, "BaseColorTex");
    const GLint u_shadow_map = glGetUniformLocation(p.scene_program, "ShadowMap");
    if (p.u_view_proj < 0 || p.u_ambient_count < 0 || p.u_light_dirs < 0 || p.u_light_colors < 0 ||
        p.u_shadow_vp < 0 || p.u_shadow_params < 0 || p.depth_u_shadow_vp < 0 ||
        u_base_color < 0 || u_shadow_map < 0) {
      p.error = "scene shader uniforms were not found";
      destroy_gl_objects(p);
      return RenderError::backend_failure;
    }
    glUseProgram(p.scene_program);
    glUniform1i(u_base_color, 0);
    glUniform1i(u_shadow_map, 1);
    glUseProgram(0);

    glGenVertexArrays(1, &p.scene_vao);
    glGenVertexArrays(1, &p.depth_vao);
    glGenBuffers(1, &p.instance_vbo);

    // 1x1 white fallback: the untextured look matches VulkanScenePass.
    glGenTextures(1, &p.white_texture);
    glBindTexture(GL_TEXTURE_2D, p.white_texture);
    const std::uint8_t white[4] = {255, 255, 255, 255};
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, white);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

    glGenTextures(1, &p.shadow_texture);
    glBindTexture(GL_TEXTURE_2D, p.shadow_texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, static_cast<GLsizei>(kShadowMapSize),
                 static_cast<GLsizei>(kShadowMapSize), 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT,
                 nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_COMPARE_MODE, GL_NONE);
    glBindTexture(GL_TEXTURE_2D, 0);

    glGenFramebuffers(1, &p.shadow_fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, p.shadow_fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, p.shadow_texture, 0);
    const GLenum no_color = GL_NONE;
    glDrawBuffers(1, &no_color);
    glReadBuffer(GL_NONE);
    const GLenum status = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (status != GL_FRAMEBUFFER_COMPLETE || glGetError() != GL_NO_ERROR) {
      p.error = "shadow framebuffer is incomplete";
      destroy_gl_objects(p);
      return RenderError::backend_failure;
    }
    p.ready = true;
    return RenderError::none;
  } catch (...) {
    p.error = "allocation failed while initializing the GLES scene pass";
    destroy_gl_objects(p);
    return RenderError::backend_failure;
  }
}

void OpenGLESScenePass::shutdown() noexcept {
  if (!impl_) return;
  if (impl_->ready) destroy_gl_objects(*impl_);
  impl_->ready = false;
}

void OpenGLESScenePass::set_mesh(std::uint32_t mesh_id, const MeshVertex* vertices,
                                 std::size_t vertex_count, const std::uint32_t* indices,
                                 std::size_t index_count) {
  if (!impl_) return;
  // Same validation rules as VulkanScenePass::set_mesh; a failed validation
  // clears the mesh, and GL buffers are (re)built on the next draw.
  bool valid = vertices && indices && vertex_count && index_count &&
      index_count <= static_cast<std::size_t>(std::numeric_limits<std::int32_t>::max()) &&
      vertex_count <= std::numeric_limits<std::size_t>::max() / sizeof(MeshVertex) &&
      index_count <= std::numeric_limits<std::size_t>::max() / sizeof(std::uint32_t);
  if (valid) {
    for (std::size_t i = 0; i < index_count; ++i)
      if (indices[i] >= vertex_count) { valid = false; break; }
  }
  Impl::CpuMesh mesh;
  if (valid) {
    mesh.vertices.assign(vertices, vertices + vertex_count);
    mesh.indices.assign(indices, indices + index_count);
  }
  impl_->cpu_meshes[mesh_id] = std::move(mesh);
  impl_->meshes_dirty = true;
}

void OpenGLESScenePass::set_instances(const std::array<float, 16>* matrices, std::size_t count) {
  if (!impl_) return;
  if (matrices && count) {
    impl_->instances.assign(matrices, matrices + count);
  } else {
    impl_->instances.clear();
  }
}

void OpenGLESScenePass::set_view_proj(const float* mat16) noexcept {
  if (!impl_ || !mat16) return;
  std::memcpy(impl_->view_proj.data(), mat16, sizeof(impl_->view_proj));
}

bool OpenGLESScenePass::set_light_direction(float x, float y, float z) noexcept {
  return impl_ && impl_->lights.set_direction(0, x, y, z);
}

bool OpenGLESScenePass::set_lights(std::span<const SceneLight> lights, float ambient) noexcept {
  return impl_ && impl_->lights.set(lights, ambient);
}

bool OpenGLESScenePass::set_shadow(float dx, float dy, float dz, float cx, float cy, float cz,
                                   float radius) noexcept {
  if (!impl_) return false;
  std::array<float, 16> camera{};
  if (!compute_shadow_camera(dx, dy, dz, cx, cy, cz, radius, camera)) return false;
  impl_->shadow_view_proj = camera;
  impl_->shadow_enabled = true;
  return true;
}

void OpenGLESScenePass::clear_shadow() noexcept {
  if (impl_) impl_->shadow_enabled = false;
}

bool OpenGLESScenePass::set_texture(const SceneTextureDesc& texture) noexcept {
  if (!impl_) return false;
  // BC7 is not core ES 3.0 (needs GL_EXT_texture_compression_bptc), so the
  // GLES pass only accepts RGBA8 chains; invalid input keeps the old texture.
  if (scene_format_is_block(texture.format)) return false;
  if (!valid_scene_texture(texture)) return false;
  try {
    Impl::CpuTexture packed;
    packed.srgb = scene_format_is_srgb(texture.format);
    packed.levels.reserve(texture.mips.size());
    packed.widths.reserve(texture.mips.size());
    packed.heights.reserve(texture.mips.size());
    for (const SceneTextureMip& mip : texture.mips) {
      // Tightly pack rows so GL_UNPACK_ROW_LENGTH stays untouched; sources
      // may come from KTX2 with any row pitch >= width * 4.
      const std::size_t row_bytes = static_cast<std::size_t>(mip.width) * 4;
      std::vector<std::uint8_t> level(row_bytes * mip.height);
      for (std::uint32_t row = 0; row < mip.height; ++row) {
        std::memcpy(level.data() + static_cast<std::size_t>(row) * row_bytes,
                    mip.data + static_cast<std::size_t>(row) * mip.row_pitch_bytes, row_bytes);
      }
      packed.levels.push_back(std::move(level));
      packed.widths.push_back(mip.width);
      packed.heights.push_back(mip.height);
    }
    impl_->cpu_texture = std::move(packed);
    impl_->has_texture = true;
    impl_->texture_dirty = true;
    return true;
  } catch (...) {
    return false;
  }
}

void OpenGLESScenePass::clear_texture() noexcept {
  if (!impl_) return;
  impl_->has_texture = false;
  impl_->texture_dirty = true;
}

namespace {
// Uploads CPU-side mesh, texture and instance state. Called at the start of
// draw() with the GL context current.
void sync_resources(OpenGLESScenePass::Impl& p) {
  if (p.meshes_dirty) {
    for (auto it = p.cpu_meshes.begin(); it != p.cpu_meshes.end();) {
      if (it->second.vertices.empty() || it->second.indices.empty()) {
        const auto gpu = p.gpu_meshes.find(it->first);
        if (gpu != p.gpu_meshes.end()) {
          if (gpu->second.vbo) glDeleteBuffers(1, &gpu->second.vbo);
          if (gpu->second.ibo) glDeleteBuffers(1, &gpu->second.ibo);
          p.gpu_meshes.erase(gpu);
        }
        it = p.cpu_meshes.erase(it);
        continue;
      }
      auto& gpu = p.gpu_meshes[it->first];
      if (!gpu.vbo) {
        glGenBuffers(1, &gpu.vbo);
        glGenBuffers(1, &gpu.ibo);
      }
      const auto& mesh = it->second;
      glBindBuffer(GL_ARRAY_BUFFER, gpu.vbo);
      glBufferData(GL_ARRAY_BUFFER,
                   static_cast<GLsizeiptr>(mesh.vertices.size() * sizeof(MeshVertex)),
                   mesh.vertices.data(), GL_STATIC_DRAW);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ibo);
      glBufferData(GL_ELEMENT_ARRAY_BUFFER,
                   static_cast<GLsizeiptr>(mesh.indices.size() * sizeof(std::uint32_t)),
                   mesh.indices.data(), GL_STATIC_DRAW);
      gpu.index_count = static_cast<GLsizei>(mesh.indices.size());
      ++it;
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    p.meshes_dirty = false;
  }
  if (p.texture_dirty) {
    if (p.texture) {
      glDeleteTextures(1, &p.texture);
      p.texture = 0;
    }
    if (p.has_texture) {
      glGenTextures(1, &p.texture);
      glBindTexture(GL_TEXTURE_2D, p.texture);
      const GLint internal = p.cpu_texture.srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8;
      for (std::size_t level = 0; level < p.cpu_texture.levels.size(); ++level) {
        const auto& bytes = p.cpu_texture.levels[level];
        glTexImage2D(GL_TEXTURE_2D, static_cast<GLint>(level), internal,
                     static_cast<GLsizei>(p.cpu_texture.widths[level]),
                     static_cast<GLsizei>(p.cpu_texture.heights[level]), 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, bytes.data());
      }
      const bool has_mips = p.cpu_texture.levels.size() > 1;
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER,
                      has_mips ? GL_LINEAR_MIPMAP_LINEAR : GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
      glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
      glBindTexture(GL_TEXTURE_2D, 0);
    }
    p.texture_dirty = false;
  }
}
}  // namespace

RenderError OpenGLESScenePass::draw(std::uint32_t width, std::uint32_t height,
                                    const std::array<float, 4>& clear_color,
                                    std::span<const SceneBatch> batches) noexcept {
  if (!impl_) return RenderError::not_initialized;
  auto& p = *impl_;
  if (!p.ready) return RenderError::not_initialized;
  if (width == 0 || height == 0) return RenderError::invalid_window;
  if (p.cpu_meshes.empty()) return RenderError::not_initialized;
  // Fail closed on unknown geometry or out-of-range instance slices before
  // touching any GL state, mirroring VulkanScenePass::draw.
  for (const SceneBatch& batch : batches) {
    const auto found = p.cpu_meshes.find(batch.mesh_id);
    if (found == p.cpu_meshes.end() || found->second.vertices.empty())
      return RenderError::backend_failure;
    if (static_cast<std::size_t>(batch.instance_offset) + batch.instance_count >
        p.instances.size())
      return RenderError::backend_failure;
  }
  try {
    drain_gl_errors();
    sync_resources(p);
    if (!p.instances.empty()) {
      glBindBuffer(GL_ARRAY_BUFFER, p.instance_vbo);
      glBufferData(GL_ARRAY_BUFFER,
                   static_cast<GLsizeiptr>(p.instances.size() * kInstanceStride),
                   p.instances.data(), GL_STREAM_DRAW);
    }
    glDisable(GL_BLEND);
    // Culling stays off until the Android asset winding is verified on a
    // device; the depth test alone gives the correct visible surface.
    glDisable(GL_CULL_FACE);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDepthMask(GL_TRUE);

    if (p.shadow_enabled && !p.instances.empty()) {
      glBindFramebuffer(GL_FRAMEBUFFER, p.shadow_fbo);
      glViewport(0, 0, static_cast<GLsizei>(kShadowMapSize), static_cast<GLsizei>(kShadowMapSize));
      glClearDepthf(1.0f);
      glClear(GL_DEPTH_BUFFER_BIT);
      glUseProgram(p.depth_program);
      const auto shadow_gl = vulkan_clip_to_gl_depth(p.shadow_view_proj);
      glUniformMatrix4fv(p.depth_u_shadow_vp, 1, GL_FALSE, shadow_gl.data());
      glBindVertexArray(p.depth_vao);
      for (const SceneBatch& batch : batches) {
        if (batch.instance_count == 0) continue;
        const auto& gpu = p.gpu_meshes.at(batch.mesh_id);
        bind_mesh_attributes(gpu.vbo, false);
        bind_instance_attributes(p.instance_vbo,
                                 static_cast<std::size_t>(batch.instance_offset) * kInstanceStride);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ibo);
        glDrawElementsInstanced(GL_TRIANGLES, gpu.index_count, GL_UNSIGNED_INT, nullptr,
                                static_cast<GLsizei>(batch.instance_count));
      }
    }

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, static_cast<GLsizei>(width), static_cast<GLsizei>(height));
    glClearColor(clear_color[0], clear_color[1], clear_color[2], clear_color[3]);
    glClearDepthf(1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glUseProgram(p.scene_program);
    const auto view_proj_gl = vulkan_clip_to_gl_depth(p.view_proj);
    glUniformMatrix4fv(p.u_view_proj, 1, GL_FALSE, view_proj_gl.data());
    const auto light_payload = p.lights.data();
    glUniform4fv(p.u_ambient_count, 1, light_payload.data());
    glUniform4fv(p.u_light_dirs, 4, light_payload.data() + 4);
    glUniform4fv(p.u_light_colors, 4, light_payload.data() + 20);
    const auto shadow_gl =
        p.shadow_enabled ? vulkan_clip_to_gl_depth(p.shadow_view_proj) : identity_matrix();
    glUniformMatrix4fv(p.u_shadow_vp, 1, GL_FALSE, shadow_gl.data());
    const float shadow_params[4] = {p.shadow_enabled && !p.instances.empty() ? 1.0f : 0.0f,
                                    1.0f / static_cast<float>(kShadowMapSize), kShadowBias, 0.0f};
    glUniform4fv(p.u_shadow_params, 1, shadow_params);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, p.texture ? p.texture : p.white_texture);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, p.shadow_texture);
    glBindVertexArray(p.scene_vao);
    for (const SceneBatch& batch : batches) {
      if (batch.instance_count == 0) continue;
      const auto& gpu = p.gpu_meshes.at(batch.mesh_id);
      bind_mesh_attributes(gpu.vbo, true);
      bind_instance_attributes(p.instance_vbo,
                               static_cast<std::size_t>(batch.instance_offset) * kInstanceStride);
      glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, gpu.ibo);
      glDrawElementsInstanced(GL_TRIANGLES, gpu.index_count, GL_UNSIGNED_INT, nullptr,
                              static_cast<GLsizei>(batch.instance_count));
    }
    glBindVertexArray(0);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    if (glGetError() != GL_NO_ERROR) return RenderError::backend_failure;
    return RenderError::none;
  } catch (...) {
    return RenderError::backend_failure;
  }
}

RenderError OpenGLESScenePass::draw_and_present(OpenGLClearESRenderer& renderer,
                                                const std::array<float, 4>& clear_color,
                                                std::span<const SceneBatch> batches) noexcept {
  const RenderError drawn = draw(renderer.width(), renderer.height(), clear_color, batches);
  if (drawn != RenderError::none) return drawn;
  return renderer.present();
}

namespace {
void destroy_gl_objects(OpenGLESScenePass::Impl& impl) noexcept {
  release_gpu_meshes(impl);
  if (impl.scene_program) glDeleteProgram(impl.scene_program);
  if (impl.depth_program) glDeleteProgram(impl.depth_program);
  if (impl.scene_vao) glDeleteVertexArrays(1, &impl.scene_vao);
  if (impl.depth_vao) glDeleteVertexArrays(1, &impl.depth_vao);
  if (impl.instance_vbo) glDeleteBuffers(1, &impl.instance_vbo);
  if (impl.white_texture) glDeleteTextures(1, &impl.white_texture);
  if (impl.texture) glDeleteTextures(1, &impl.texture);
  if (impl.shadow_texture) glDeleteTextures(1, &impl.shadow_texture);
  if (impl.shadow_fbo) glDeleteFramebuffers(1, &impl.shadow_fbo);
  impl.scene_program = impl.depth_program = 0;
  impl.scene_vao = impl.depth_vao = 0;
  impl.instance_vbo = 0;
  impl.white_texture = impl.texture = impl.shadow_texture = 0;
  impl.shadow_fbo = 0;
  impl.texture_dirty = impl.has_texture;
  impl.meshes_dirty = !impl.cpu_meshes.empty();
  impl.ready = false;
}
}  // namespace
}  // namespace poko::rhi
#else
#include <new>
namespace poko::rhi {
struct OpenGLESScenePass::Impl {};
OpenGLESScenePass::OpenGLESScenePass() noexcept = default;
OpenGLESScenePass::~OpenGLESScenePass() = default;
bool OpenGLESScenePass::initialized() const noexcept { return false; }
const std::string& OpenGLESScenePass::last_error() const noexcept {
  static const std::string empty;
  return empty;
}
RenderError OpenGLESScenePass::initialize() noexcept { return RenderError::unsupported_window_system; }
void OpenGLESScenePass::shutdown() noexcept {}
void OpenGLESScenePass::set_mesh(std::uint32_t, const MeshVertex*, std::size_t, const std::uint32_t*,
                                 std::size_t) {}
void OpenGLESScenePass::set_instances(const std::array<float, 16>*, std::size_t) {}
void OpenGLESScenePass::set_view_proj(const float*) noexcept {}
bool OpenGLESScenePass::set_light_direction(float, float, float) noexcept { return false; }
bool OpenGLESScenePass::set_lights(std::span<const SceneLight>, float) noexcept { return false; }
bool OpenGLESScenePass::set_shadow(float, float, float, float, float, float, float) noexcept {
  return false;
}
void OpenGLESScenePass::clear_shadow() noexcept {}
bool OpenGLESScenePass::set_texture(const SceneTextureDesc&) noexcept { return false; }
void OpenGLESScenePass::clear_texture() noexcept {}
RenderError OpenGLESScenePass::draw(std::uint32_t, std::uint32_t, const std::array<float, 4>&,
                                    std::span<const SceneBatch>) noexcept {
  return RenderError::not_initialized;
}
RenderError OpenGLESScenePass::draw_and_present(OpenGLClearESRenderer&, const std::array<float, 4>&,
                                                std::span<const SceneBatch>) noexcept {
  return RenderError::not_initialized;
}
}  // namespace poko::rhi
#endif
