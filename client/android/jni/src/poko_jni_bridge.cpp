#include "poko/android/poko_jni_bridge.hpp"
#include "poko/studio/ui_android_a11y.hpp"

#include <atomic>
#include <cmath>
#include <cstring>
#include <limits>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_set>
#include <utility>

#if defined(__ANDROID__)
#include "poko/render/camera.hpp"
#include "poko/rhi/device/opengles_scene_pass.hpp"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include <android/log.h>
#include <android/native_window_jni.h>
#include <array>
#include <new>
#include <vector>
#endif

namespace poko::android {

namespace {

thread_local std::int32_t g_last_error = kJniOk;

// One mutex for the live-handle registry AND the join state the detached
// join thread writes (join_error, packed_ticket): every join-state write and
// every JNI reader takes it, so the ownership rule stays trivial.
std::mutex& registry_mutex() {
  static std::mutex m;
  return m;
}

std::unordered_set<NativeEngineHandle*>& live_handles() {
  static std::unordered_set<NativeEngineHandle*> handles;
  return handles;
}

void set_error(std::int32_t err, std::int32_t* out_error) noexcept {
  g_last_error = err;
  if (out_error) *out_error = err;
}

// OD-2: packs the session ticket for the Kotlin side as
// "session|slot|version|nonce|key_hex|tick" (key hex, lower case).
std::string pack_ticket(const poko::client::control::JoinTicket& ticket) {
  static const char* digits = "0123456789abcdef";
  std::string key_hex;
  key_hex.reserve(ticket.frame_key.size() * 2);
  for (const std::uint8_t b : ticket.frame_key) {
    key_hex.push_back(digits[b >> 4]);
    key_hex.push_back(digits[b & 0xF]);
  }
  std::string out = std::to_string(ticket.session_id);
  out += '|';
  out += std::to_string(ticket.slot_id);
  out += '|';
  out += std::to_string(ticket.version);
  out += '|';
  out += std::to_string(ticket.nonce);
  out += '|';
  out += key_hex;
  out += '|';
  out += std::to_string(ticket.tick);
  return out;
}

// Validates "ws://host[:port]" for the smoke's loopback ws:// joins. Returns
// the host and port; wss:// is refused (the Android build links no TLS
// backend — see native/CMakeLists.txt).
bool parse_ws_endpoint(const std::string& url,
                       std::string& out_host,
                       std::uint16_t& out_port) noexcept {
  static constexpr std::string_view kWs = "ws://";
  if (url.rfind(kWs, 0) != 0) return false;
  const std::string rest = url.substr(kWs.size());
  if (rest.empty() || rest.find('/') != std::string::npos) return false;
  const std::size_t colon = rest.find(':');
  out_host = colon == std::string::npos ? rest : rest.substr(0, colon);
  if (out_host.empty()) return false;
  out_port = 80;
  if (colon != std::string::npos) {
    const std::string port_str = rest.substr(colon + 1);
    if (port_str.empty() || port_str.size() > 5 ||
        port_str.find_first_not_of("0123456789") != std::string::npos) {
      return false;
    }
    const int port = std::stoi(port_str);
    if (port <= 0 || port > 65535) return false;
    out_port = static_cast<std::uint16_t>(port);
  }
  return true;
}

// The join thread body: connect → sign-in → join on the owned transport,
// reporting progression through the handle's atomic status. Never throws.
void run_join_thread(NativeEngineHandle* h,
                     std::string host,
                     std::uint16_t port,
                     std::string id_token,
                     std::string request_id,
                     int timeout_ms) noexcept {
  poko::client::net::TransportEndpoint ep;
  ep.host = std::move(host);
  ep.ws_port = port;
  ep.udp_port = port;
  ep.preferred = poko::client::net::TransportKind::websocket;
  try {
    if (!h->transport->connect_and_join(ep, id_token, request_id, timeout_ms)) {
      {
        std::lock_guard<std::mutex> lock(registry_mutex());
        h->join_error = h->transport->status().last_error;
      }
      h->join_status.store(kJoinStatusFailed, std::memory_order_release);
      return;
    }
    {
      std::lock_guard<std::mutex> lock(registry_mutex());
      h->packed_ticket = pack_ticket(h->transport->ticket());
    }
    h->join_status.store(kJoinStatusJoined, std::memory_order_release);
  } catch (...) {
    {
      std::lock_guard<std::mutex> lock(registry_mutex());
      h->join_error = "join thread exception";
    }
    h->join_status.store(kJoinStatusFailed, std::memory_order_release);
  }
}

// Minimal deterministic config decoder: 16-byte little-endian header
// [abi_version:u32, width:u32, height:u32, dpi_scale:f32].
bool decode_config(const std::uint8_t* bytes,
                   std::size_t len,
                   NativeEngineConfig& out,
                   std::int32_t& out_err) noexcept {
  if (!bytes) {
    out_err = kJniErrorNull;
    return false;
  }
  if (len != 16) {
    out_err = kJniErrorInvalidConfig;
    return false;
  }
  std::memcpy(&out.abi_version, bytes + 0, 4);
  std::memcpy(&out.width, bytes + 4, 4);
  std::memcpy(&out.height, bytes + 8, 4);
  std::memcpy(&out.dpi_scale, bytes + 12, 4);
  if (out.abi_version != kNativeAbiVersion) {
    out_err = kJniErrorAbiMismatch;
    return false;
  }
  if (out.width == 0 || out.height == 0 || !(out.dpi_scale > 0.0f)) {
    out_err = kJniErrorInvalidConfig;
    return false;
  }
  out_err = kJniOk;
  return true;
}

poko::studio::Node default_native_ui_tree() {
  using namespace poko::studio;
  Node root;
  root.id = "poko_game_root";
  root.type = NodeType::Panel;
  root.layout.width = Size{SizeKind::Fill, 0, 0};
  root.layout.height = Size{SizeKind::Fill, 0, 0};

  Node play_btn;
  play_btn.id = "poko_play_button";
  play_btn.type = NodeType::BevelButton;
  play_btn.text = "Play game";
  play_btn.layout.anchor = Anchor::Center;
  play_btn.layout.width = Size{SizeKind::Fixed, 360, 0};
  play_btn.layout.height = Size{SizeKind::Fixed, 96, 0};
  play_btn.events.push_back(EventBinding{"onClick", "onPlay"});

  Node status_label;
  status_label.id = "poko_status_label";
  status_label.type = NodeType::Label;
  status_label.text = "PokoX engine ready";
  status_label.layout.anchor = Anchor::Bottom;
  status_label.layout.offset.y = Size{SizeKind::Fixed, 160, 0};
  status_label.layout.width = Size{SizeKind::Fixed, 420, 0};
  status_label.layout.height = Size{SizeKind::Fixed, 64, 0};

  root.children.push_back(std::move(play_btn));
  root.children.push_back(std::move(status_label));
  return root;
}

template <typename T>
void append_le(std::vector<std::uint8_t>& buf, T value) {
  const auto* p = reinterpret_cast<const std::uint8_t*>(&value);
  buf.insert(buf.end(), p, p + sizeof(T));
}

void append_str(std::vector<std::uint8_t>& buf, const std::string& s) {
  const std::uint16_t len = static_cast<std::uint16_t>(
      s.size() > std::numeric_limits<std::uint16_t>::max()
          ? std::numeric_limits<std::uint16_t>::max()
          : s.size());
  append_le<std::uint16_t>(buf, len);
  buf.insert(buf.end(), s.begin(), s.begin() + len);
}

}  // namespace

jlong create_native_handle(const std::uint8_t* config_bytes,
                           std::size_t config_len,
                           std::int32_t* out_error) noexcept {
  try {
    NativeEngineConfig cfg{};
    std::int32_t err = kJniOk;
    if (!decode_config(config_bytes, config_len, cfg, err)) {
      set_error(err, out_error);
      return 0;
    }
    auto handle = std::make_unique<NativeEngineHandle>();
    handle->abi_version = cfg.abi_version;
    handle->width = cfg.width;
    handle->height = cfg.height;
    handle->dpi_scale = cfg.dpi_scale;
    handle->ui_root = default_native_ui_tree();
    NativeEngineHandle* raw = handle.release();
    {
      std::lock_guard<std::mutex> lock(registry_mutex());
      live_handles().insert(raw);
    }
    set_error(kJniOk, out_error);
    return reinterpret_cast<jlong>(raw);
  } catch (...) {
    set_error(kJniErrorException, out_error);
    return 0;
  }
}

#if defined(__ANDROID__)
namespace {

// R1: the Android product scene — an arena the GLES scene pass draws in
// place of the old clear-only frame: floor, four pillars and two goal pads
// instanced from one procedural box mesh (the Android shell has no PMES
// asset loader yet), lit by key + fill lights with a shadow map from the key
// light, framed by the engine's OrbitCamera.
constexpr std::uint32_t kFloorMesh = 1;
constexpr std::uint32_t kPillarMesh = 2;
constexpr std::uint32_t kGoalPadMesh = 3;
constexpr float kArenaHalfExtent = 4.0f;

poko::rhi::MeshVertex scene_vertex(float px, float py, float pz, float nx, float ny, float nz,
                                   float u, float v) {
  poko::rhi::MeshVertex vertex{};
  vertex.position[0] = px;
  vertex.position[1] = py;
  vertex.position[2] = pz;
  vertex.normal[0] = nx;
  vertex.normal[1] = ny;
  vertex.normal[2] = nz;
  vertex.uv[0] = u;
  vertex.uv[1] = v;
  return vertex;
}

void append_unit_box(std::vector<poko::rhi::MeshVertex>& vertices,
                     std::vector<std::uint32_t>& indices) {
  struct Face {
    float normal[3];
    float tangent[3];
    float bitangent[3];
  };
  const Face faces[6] = {
      {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},    // +z
      {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},  // -z
      {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}},   // +x
      {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},   // -x
      {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},   // +y
      {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},   // -y
  };
  for (const Face& face : faces) {
    const std::uint32_t base = static_cast<std::uint32_t>(vertices.size());
    for (int corner = 0; corner < 4; ++corner) {
      const float su = (corner == 1 || corner == 2) ? 0.5f : -0.5f;
      const float sv = corner >= 2 ? 0.5f : -0.5f;
      vertices.push_back(scene_vertex(
          face.normal[0] * 0.5f + face.tangent[0] * su + face.bitangent[0] * sv,
          face.normal[1] * 0.5f + face.tangent[1] * su + face.bitangent[1] * sv,
          face.normal[2] * 0.5f + face.tangent[2] * su + face.bitangent[2] * sv, face.normal[0],
          face.normal[1], face.normal[2], su + 0.5f, sv + 0.5f));
    }
    indices.insert(indices.end(), {base, base + 1, base + 2, base, base + 2, base + 3});
  }
}

std::array<float, 16> arena_model(float tx, float ty, float tz, float sx, float sy, float sz) {
  std::array<float, 16> model{};
  model[0] = sx;
  model[5] = sy;
  model[10] = sz;
  model[15] = 1.0f;
  model[12] = tx;
  model[13] = ty;
  model[14] = tz;
  return model;
}

bool configure_android_scene(poko::rhi::OpenGLESScenePass& pass) {
  try {
    std::vector<poko::rhi::MeshVertex> vertices;
    std::vector<std::uint32_t> indices;
    // Floor: one quad on y = 0 spanning +-kArenaHalfExtent, facing +y.
    vertices = {
        scene_vertex(-kArenaHalfExtent, 0.0f, kArenaHalfExtent, 0, 1, 0, 0, 0),
        scene_vertex(kArenaHalfExtent, 0.0f, kArenaHalfExtent, 0, 1, 0, 1, 0),
        scene_vertex(kArenaHalfExtent, 0.0f, -kArenaHalfExtent, 0, 1, 0, 1, 1),
        scene_vertex(-kArenaHalfExtent, 0.0f, -kArenaHalfExtent, 0, 1, 0, 0, 1)};
    indices = {0, 1, 2, 0, 2, 3};
    pass.set_mesh(kFloorMesh, vertices.data(), vertices.size(), indices.data(), indices.size());
    vertices.clear();
    indices.clear();
    append_unit_box(vertices, indices);
    pass.set_mesh(kPillarMesh, vertices.data(), vertices.size(), indices.data(), indices.size());
    pass.set_mesh(kGoalPadMesh, vertices.data(), vertices.size(), indices.data(), indices.size());

    std::array<std::array<float, 16>, 7> models{};
    models[0] = arena_model(0.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f);
    models[1] = arena_model(-2.6f, 1.5f, -2.6f, 0.8f, 3.0f, 0.8f);
    models[2] = arena_model(2.6f, 1.5f, -2.6f, 0.8f, 3.0f, 0.8f);
    models[3] = arena_model(-2.6f, 1.5f, 2.6f, 0.8f, 3.0f, 0.8f);
    models[4] = arena_model(2.6f, 1.5f, 2.6f, 0.8f, 3.0f, 0.8f);
    models[5] = arena_model(-1.9f, 0.1f, 0.0f, 1.6f, 0.2f, 1.6f);
    models[6] = arena_model(1.9f, 0.1f, 0.0f, 1.6f, 0.2f, 1.6f);
    pass.set_instances(models.data(), models.size());

    std::array<poko::rhi::SceneLight, 2> lights{};
    lights[0].direction = {0.4f, 0.8f, 0.5f};
    lights[0].color = {1.0f, 0.98f, 0.92f};
    lights[0].intensity = 1.0f;
    lights[1].direction = {-0.5f, 0.35f, -0.6f};
    lights[1].color = {0.55f, 0.65f, 0.85f};
    lights[1].intensity = 0.6f;
    return pass.set_lights(lights, 0.22f) &&
           pass.set_shadow(0.4f, 0.8f, 0.5f, 0.0f, 1.2f, 0.0f, 8.0f);
  } catch (...) {
    return false;
  }
}

poko::rhi::RenderError draw_android_scene(poko::rhi::OpenGLESScenePass& pass,
                                          const NativeEngineHandle* ptr) {
  poko::render::OrbitCamera camera;
  camera.set_target(0.0f, 0.8f, 0.0f);
  camera.set_viewport(ptr->width, ptr->height);
  const float yaw = 0.6f + static_cast<float>(ptr->frame_count % 3600) * 0.004f;
  camera.set_aim(yaw, 0.5f, 17.5f);
  const auto view_proj = camera.view_proj();
  pass.set_view_proj(view_proj.data());
  static const std::array<poko::rhi::SceneBatch, 3> batches = {{
      {kFloorMesh, 0, 1},
      {kPillarMesh, 1, 4},
      {kGoalPadMesh, 5, 2},
  }};
  const std::array<float, 4> clear = {0.05f, 0.06f, 0.10f, 1.0f};
  return pass.draw(ptr->width, ptr->height, clear, batches);
}

}  // namespace
#endif

void release_surface_resources(NativeEngineHandle* ptr) noexcept {
#if defined(__ANDROID__)
  // The pass' GL objects die with the EGL context; its destructor never
  // touches GL, so delete it before tearing the context down.
  if (ptr->scene_pass) {
    delete static_cast<poko::rhi::OpenGLESScenePass*>(ptr->scene_pass);
    ptr->scene_pass = nullptr;
  }
  if (ptr->egl_state) {
    struct EglState {
      EGLDisplay display = EGL_NO_DISPLAY;
      EGLContext context = EGL_NO_CONTEXT;
      EGLSurface surface = EGL_NO_SURFACE;
    };
    auto* egl = static_cast<EglState*>(ptr->egl_state);
    if (egl->display != EGL_NO_DISPLAY) {
      eglMakeCurrent(egl->display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
      if (egl->surface != EGL_NO_SURFACE) eglDestroySurface(egl->display, egl->surface);
      if (egl->context != EGL_NO_CONTEXT) eglDestroyContext(egl->display, egl->context);
      eglTerminate(egl->display);
    }
    delete egl;
    ptr->egl_state = nullptr;
  }
  if (ptr->native_window) {
    ANativeWindow_release(static_cast<ANativeWindow*>(ptr->native_window));
    ptr->native_window = nullptr;
  }
#else
  ptr->native_window = nullptr;
  ptr->egl_state = nullptr;
#endif
  ptr->has_surface = false;
}

void destroy_native_handle(jlong handle) noexcept {
  try {
    if (handle == 0) return;
    // The JNI ABI carries the handle as a jlong; the registry lookup below
    // is what makes the round-trip safe.
    // NOLINTNEXTLINE(performance-no-int-to-ptr)
    auto* ptr = reinterpret_cast<NativeEngineHandle*>(handle);
    bool removed = false;
    {
      std::lock_guard<std::mutex> lock(registry_mutex());
      removed = live_handles().erase(ptr) > 0;
    }
    if (removed) {
      // OD-2: unwind the join thread before freeing the handle it points at.
      // Tearing the transport down first is what aborts the thread's
      // blocking transacts (they fail closed on the closed socket).
      if (ptr->join_thread.joinable()) {
        try {
          if (ptr->transport) ptr->transport->disconnect();
        } catch (...) {
        }
        try {
          ptr->join_thread.join();
        } catch (...) {
        }
      }
      ptr->transport.reset();
      release_surface_resources(ptr);
      ptr->magic = 0;
      delete ptr;
    }
  } catch (...) {
    g_last_error = kJniErrorException;
  }
}

NativeEngineHandle* from_jlong(jlong handle) noexcept {
  if (handle == 0) return nullptr;
  // NOLINTNEXTLINE(performance-no-int-to-ptr)
  auto* ptr = reinterpret_cast<NativeEngineHandle*>(handle);
  std::lock_guard<std::mutex> lock(registry_mutex());
  if (live_handles().find(ptr) == live_handles().end()) return nullptr;
  return ptr->magic == 0x504F4B4Fu ? ptr : nullptr;
}

std::int32_t last_jni_error() noexcept { return g_last_error; }

}  // namespace poko::android

extern "C" {

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeCreate(
    JNIEnv* env, jclass, jbyteArray config_bytes) {
  try {
    if (!config_bytes) {
      (void)poko::android::create_native_handle(nullptr, 0, nullptr);
      return 0;
    }
#if defined(__ANDROID__) || defined(POKO_USE_REAL_JNI)
    if (!env) return 0;
    const jsize len = env->GetArrayLength(config_bytes);
    if (len <= 0) {
      return poko::android::create_native_handle(nullptr, 0, nullptr);
    }
    jbyte* elems = env->GetByteArrayElements(config_bytes, nullptr);
    if (!elems) return 0;
    const jlong out = poko::android::create_native_handle(
        reinterpret_cast<const std::uint8_t*>(elems), static_cast<std::size_t>(len));
    env->ReleaseByteArrayElements(config_bytes, elems, JNI_ABORT);
    return out;
#else
    // Unit-test path without a JVM: jbyteArray points to a 16-byte config buffer.
    (void)env;
    return poko::android::create_native_handle(
        reinterpret_cast<const std::uint8_t*>(config_bytes), 16);
#endif
  } catch (...) {
    return 0;
  }
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeLastError(
    JNIEnv*, jclass) {
  return poko::android::last_jni_error();
}

JNIEXPORT void JNICALL Java_com_poko_client_PokoNativeBridge_nativeDestroy(
    JNIEnv*, jclass, jlong handle) {
  poko::android::destroy_native_handle(handle);
}

JNIEXPORT jboolean JNICALL Java_com_poko_client_PokoNativeBridge_nativeIsValidHandle(
    JNIEnv*, jclass, jlong handle) {
  return poko::android::from_jlong(handle) != nullptr ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeSetSurface(
    JNIEnv* env, jclass, jlong handle, jobject surface) {
  try {
    auto* ptr = poko::android::from_jlong(handle);
    if (!ptr) return poko::android::kJniErrorNull;
    poko::android::release_surface_resources(ptr);
    if (!surface) return poko::android::kJniOk;
#if defined(__ANDROID__)
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) return poko::android::kJniErrorInvalidConfig;
    ptr->native_window = win;
    ptr->width = static_cast<std::uint32_t>(ANativeWindow_getWidth(win));
    ptr->height = static_cast<std::uint32_t>(ANativeWindow_getHeight(win));
    struct EglState {
      EGLDisplay display = EGL_NO_DISPLAY;
      EGLContext context = EGL_NO_CONTEXT;
      EGLSurface surface = EGL_NO_SURFACE;
    };
    auto* egl = new EglState{};
    egl->display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (egl->display != EGL_NO_DISPLAY && eglInitialize(egl->display, nullptr, nullptr)) {
      const EGLint cfg_attrs[] = {
          EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
          EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
          EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8,
          EGL_NONE};
      EGLConfig cfg = nullptr;
      EGLint num_cfg = 0;
      if (eglChooseConfig(egl->display, cfg_attrs, &cfg, 1, &num_cfg) && num_cfg > 0) {
        const EGLint ctx_attrs[] = {EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE};
        egl->context = eglCreateContext(egl->display, cfg, EGL_NO_CONTEXT, ctx_attrs);
        egl->surface = eglCreateWindowSurface(egl->display, cfg, win, nullptr);
      }
    }
    ptr->egl_state = egl;
#else
    (void)env;
    ptr->native_window = surface;
#endif
    ptr->has_surface = true;
    return poko::android::kJniOk;
  } catch (...) {
    return poko::android::kJniErrorException;
  }
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeFrame(
    JNIEnv*, jclass, jlong handle, jdouble dt) {
  try {
    auto* ptr = poko::android::from_jlong(handle);
    if (!ptr) return poko::android::kJniErrorNull;
    if (ptr->paused) return poko::android::kJniOk;
    if (!(dt >= 0.0)) return poko::android::kJniErrorInvalidConfig;
    ++ptr->frame_count;
#if defined(__ANDROID__)
    if (ptr->egl_state) {
      struct EglState {
        EGLDisplay display;
        EGLContext context;
        EGLSurface surface;
      };
      auto* egl = static_cast<EglState*>(ptr->egl_state);
      if (egl->display != EGL_NO_DISPLAY && egl->surface != EGL_NO_SURFACE &&
          egl->context != EGL_NO_CONTEXT) {
        if (eglMakeCurrent(egl->display, egl->surface, egl->surface, egl->context)) {
          auto* pass = static_cast<poko::rhi::OpenGLESScenePass*>(ptr->scene_pass);
          if (!pass) {
            auto* created = new (std::nothrow) poko::rhi::OpenGLESScenePass();
            if (created) {
              const poko::rhi::RenderError init = created->initialize();
              if (init == poko::rhi::RenderError::none &&
                  poko::android::configure_android_scene(*created)) {
                pass = created;
                ptr->scene_pass = pass;
              } else {
                __android_log_print(ANDROID_LOG_ERROR, "PokoRender",
                                    "GLES scene pass init failed (%d): %s",
                                    static_cast<int>(init), created->last_error().c_str());
                delete created;
              }
            }
          }
          bool drawn = false;
          if (pass) {
            const poko::rhi::RenderError frame = poko::android::draw_android_scene(*pass, ptr);
            if (frame == poko::rhi::RenderError::none) {
              eglSwapBuffers(egl->display, egl->surface);
              drawn = true;
            }
          }
          if (!drawn) {
            // R1 fallback: the 2D clear frame the shell shipped with, used
            // when GLES3 init or a scene draw fails.
            const float pulse =
                0.12f + 0.08f * std::sin(static_cast<float>(ptr->frame_count) * 0.05f);
            glViewport(0, 0, static_cast<GLsizei>(ptr->width), static_cast<GLsizei>(ptr->height));
            glClearColor(0.07f, pulse, 0.22f, 1.0f);
            glClear(GL_COLOR_BUFFER_BIT);
            eglSwapBuffers(egl->display, egl->surface);
          }
        }
      }
    }
#endif
    return poko::android::kJniOk;
  } catch (...) {
    return poko::android::kJniErrorException;
  }
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeInput(
    JNIEnv*, jclass, jlong handle, jint kind, jfloat x, jfloat y, jint, jint) {
  try {
    auto* ptr = poko::android::from_jlong(handle);
    if (!ptr) return poko::android::kJniErrorNull;
    ++ptr->input_count;
    ptr->last_input_kind = kind;
    ptr->last_input_x = x;
    ptr->last_input_y = y;
    return poko::android::kJniOk;
  } catch (...) {
    return poko::android::kJniErrorException;
  }
}

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeFrameCount(
    JNIEnv*, jclass, jlong handle) {
  auto* ptr = poko::android::from_jlong(handle);
  return ptr ? static_cast<jlong>(ptr->frame_count) : 0;
}

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeInputCount(
    JNIEnv*, jclass, jlong handle) {
  auto* ptr = poko::android::from_jlong(handle);
  return ptr ? static_cast<jlong>(ptr->input_count) : 0;
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativePause(
    JNIEnv*, jclass, jlong handle) {
  try {
    auto* ptr = poko::android::from_jlong(handle);
    if (!ptr) return poko::android::kJniErrorNull;
    ptr->paused = true;
    return poko::android::kJniOk;
  } catch (...) {
    return poko::android::kJniErrorException;
  }
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeResume(
    JNIEnv*, jclass, jlong handle) {
  try {
    auto* ptr = poko::android::from_jlong(handle);
    if (!ptr) return poko::android::kJniErrorNull;
    ptr->paused = false;
    return poko::android::kJniOk;
  } catch (...) {
    return poko::android::kJniErrorException;
  }
}

JNIEXPORT jboolean JNICALL Java_com_poko_client_PokoNativeBridge_nativeIsPaused(
    JNIEnv*, jclass, jlong handle) {
  auto* ptr = poko::android::from_jlong(handle);
  return (ptr && ptr->paused) ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT jbyteArray JNICALL Java_com_poko_client_PokoNativeBridge_nativeAccessibilityTree(
    JNIEnv* env, jclass, jlong handle) {
  try {
    if (!env) return nullptr;
    auto* ptr = poko::android::from_jlong(handle);
    if (!ptr) return nullptr;

    const poko::studio::LayoutRect viewport{
        0.0,
        0.0,
        static_cast<double>(ptr->width),
        static_cast<double>(ptr->height),
    };
    const auto tree = poko::studio::build_android_a11y_tree(ptr->ui_root, viewport, 1.0);
    if (!tree.ok()) return nullptr;

    std::vector<std::uint8_t> buf;
    buf.reserve(tree.nodes.size() * 64);
    poko::android::append_le<std::uint32_t>(buf, static_cast<std::uint32_t>(tree.nodes.size()));
    for (const auto& node : tree.nodes) {
      poko::android::append_le<std::int32_t>(buf, node.virtual_id);
      poko::android::append_le<std::int32_t>(buf, node.parent_virtual_id);
      poko::android::append_le<std::int32_t>(buf, node.bounds.left);
      poko::android::append_le<std::int32_t>(buf, node.bounds.top);
      poko::android::append_le<std::int32_t>(buf, node.bounds.right);
      poko::android::append_le<std::int32_t>(buf, node.bounds.bottom);
      poko::android::append_le<std::uint32_t>(buf, node.actions);
      std::uint8_t flags = 0;
      if (node.focusable) flags |= 1u << 0;
      if (node.clickable) flags |= 1u << 1;
      if (node.checkable) flags |= 1u << 2;
      if (node.editable) flags |= 1u << 3;
      if (node.scrollable) flags |= 1u << 4;
      if (node.selected) flags |= 1u << 5;
      if (node.interactive) flags |= 1u << 6;
      if (node.visible != "hidden") flags |= 1u << 7;
      poko::android::append_le<std::uint8_t>(buf, flags);
      const std::uint16_t child_count = static_cast<std::uint16_t>(
          node.children.size() > std::numeric_limits<std::uint16_t>::max()
              ? std::numeric_limits<std::uint16_t>::max()
              : node.children.size());
      poko::android::append_le<std::uint16_t>(buf, child_count);
      for (std::uint16_t i = 0; i < child_count; ++i) {
        poko::android::append_le<std::int32_t>(buf, node.children[i]);
      }
      poko::android::append_str(buf, node.class_name);
      poko::android::append_str(buf, node.text);
      poko::android::append_str(buf, node.content_description);
    }

#if defined(__ANDROID__) || defined(POKO_USE_REAL_JNI)
    jbyteArray arr = env->NewByteArray(static_cast<jsize>(buf.size()));
    if (!arr) return nullptr;
    env->SetByteArrayRegion(arr, 0, static_cast<jsize>(buf.size()),
                            reinterpret_cast<const jbyte*>(buf.data()));
    return arr;
#else
    // Host unit tests do not have a JVM. Building this branch still verifies
    // the shared accessibility-tree serialization without dereferencing the
    // intentionally opaque fallback JNIEnv.
    (void)env;
    return nullptr;
#endif
  } catch (...) {
    return nullptr;
  }
}

}  // extern "C"

namespace poko::android {

void set_native_ui_tree(jlong handle, poko::studio::Node root) noexcept {
  auto* ptr = from_jlong(handle);
  if (ptr) {
    ptr->ui_root = std::move(root);
  }
}

namespace {

// Reads a jstring into std::string; empty on null. Only called from exports
// that have already null-checked the env.
std::string to_std_string(JNIEnv* env, jstring s) {
  if (!s) return {};
#if defined(__ANDROID__) || defined(POKO_USE_REAL_JNI)
  const char* chars = env->GetStringUTFChars(s, nullptr);
  if (!chars) return {};
  std::string out(chars);
  env->ReleaseStringUTFChars(s, chars);
  return out;
#else
  // Host unit-test path without a JVM: jstring points at a C string.
  (void)env;
  return std::string(reinterpret_cast<char*>(s));
#endif
}

jstring new_jstring(JNIEnv* env, const std::string& s) {
#if defined(__ANDROID__) || defined(POKO_USE_REAL_JNI)
  return env->NewStringUTF(s.c_str());
#else
  // Host unit-test path without a JVM: there is no NewStringUTF, so stash a
  // copy and hand back its pointer — the test reads it before the next call.
  static std::string host_test_string;
  host_test_string = s;
  return reinterpret_cast<jstring>(host_test_string.data());
#endif
}

// Validates the handle and the endpoint, resets the join plane, and launches
// the join thread. Returns 0 and sets the thread-local error on failure;
// non-zero (the handle) when the join is in flight.
jlong join_start_impl(NativeEngineHandle* h,
                      JNIEnv* env,
                      jstring endpoint,
                      jstring id_token,
                      jstring request_id,
                      jint timeout_ms) noexcept {
  if (!h) {
    set_error(kJniErrorNull, nullptr);
    return 0;
  }
  if (timeout_ms <= 0) {
    set_error(kJniErrorInvalidConfig, nullptr);
    return 0;
  }
  std::string host;
  std::uint16_t port = 0;
  if (!parse_ws_endpoint(to_std_string(env, endpoint), host, port)) {
    set_error(kJniErrorInvalidConfig, nullptr);
    return 0;
  }
  {
    std::lock_guard<std::mutex> lock(registry_mutex());
    const std::int32_t status = h->join_status.load(std::memory_order_relaxed);
    if (status != kJoinStatusIdle && status != kJoinStatusFailed) {
      // A join is already in flight or joined; never double-start.
      set_error(kJniErrorInvalidConfig, nullptr);
      return 0;
    }
    h->join_error.clear();
    h->packed_ticket.clear();
  }
  h->transport = std::make_unique<poko::client::net::GameTransport>();
  h->join_status.store(kJoinStatusConnecting, std::memory_order_release);
  // A Failed join leaves a finished-but-joinable thread; joining it (returns
  // immediately) makes the reassignment below safe. Close/destroy paths
  // arrive here already joined.
  if (h->join_thread.joinable()) {
    try {
      h->join_thread.join();
    } catch (...) {
    }
  }
  try {
    h->join_thread = std::thread(run_join_thread, h, std::move(host), port,
                                 to_std_string(env, id_token),
                                 to_std_string(env, request_id), timeout_ms);
  } catch (...) {
    h->join_status.store(kJoinStatusFailed, std::memory_order_release);
    {
      std::lock_guard<std::mutex> lock(registry_mutex());
      h->join_error = "could not start the join thread";
    }
    set_error(kJniErrorException, nullptr);
    return 0;
  }
  // The thread stays joinable — close and destroy join it before freeing the
  // transport it points at. Detaching here would turn close into a race.
  set_error(kJniOk, nullptr);
  return reinterpret_cast<jlong>(h);
}

// Tears the join plane down in the only safe order: abort the thread's
// blocking transacts (socket close), join the thread, then free the
// transport. Never throws. The thread needs the registry mutex to record its
// outcome, so the join never happens under the lock.
void join_close_impl(NativeEngineHandle* h) noexcept {
  if (!h) return;
  {
    std::lock_guard<std::mutex> lock(registry_mutex());
    if (h->transport) h->transport->disconnect();
    // Close is a full reset: back to Idle means no ticket, no error.
    h->packed_ticket.clear();
    h->join_error.clear();
  }
  if (h->join_thread.joinable()) {
    try {
      h->join_thread.join();
    } catch (...) {
      // Already joined — nothing to do.
    }
  }
  {
    std::lock_guard<std::mutex> lock(registry_mutex());
    h->transport.reset();
    h->join_status.store(kJoinStatusIdle, std::memory_order_release);
  }
}

}  // namespace

}  // namespace poko::android

extern "C" {

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinStart(
    JNIEnv* env, jclass, jlong handle, jstring endpoint, jstring id_token,
    jstring request_id, jint timeout_ms) {
  return poko::android::join_start_impl(poko::android::from_jlong(handle), env,
                                        endpoint, id_token, request_id,
                                        timeout_ms);
}

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinStatus(
    JNIEnv*, jclass, jlong handle) {
  auto* ptr = poko::android::from_jlong(handle);
  if (!ptr) return poko::android::kJniErrorNull;
  return ptr->join_status.load(std::memory_order_acquire);
}

JNIEXPORT jstring JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinTicket(
    JNIEnv* env, jclass, jlong handle) {
#if defined(__ANDROID__) || defined(POKO_USE_REAL_JNI)
  if (!env) return nullptr;
#else
  (void)env;  // host-test path: no JVM, env is the opaque fallback
#endif
  auto* ptr = poko::android::from_jlong(handle);
  if (!ptr) return nullptr;
  std::string packed;
  {
    std::lock_guard<std::mutex> lock(poko::android::registry_mutex());
    packed = ptr->packed_ticket;
  }
  if (packed.empty()) return nullptr;
  return poko::android::new_jstring(env, packed);
}

JNIEXPORT jboolean JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinSendInput(
    JNIEnv*, jclass, jlong handle, jint field_id, jlong value) {
  auto* ptr = poko::android::from_jlong(handle);
  if (!ptr) return JNI_FALSE;
  // Borrowing the transport under the registry mutex makes the
  // borrow-vs-close decision atomic with join_close_impl's teardown.
  poko::client::net::GameTransport* transport = nullptr;
  {
    std::lock_guard<std::mutex> lock(poko::android::registry_mutex());
    transport = ptr->transport.get();
  }
  if (!transport) return JNI_FALSE;
  try {
    return transport->send_input(static_cast<std::uint32_t>(field_id),
                                 static_cast<std::int64_t>(value))
               ? JNI_TRUE
               : JNI_FALSE;
  } catch (...) {
    return JNI_FALSE;
  }
}

JNIEXPORT void JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinClose(
    JNIEnv*, jclass, jlong handle) {
  poko::android::join_close_impl(poko::android::from_jlong(handle));
}

}  // extern "C"
