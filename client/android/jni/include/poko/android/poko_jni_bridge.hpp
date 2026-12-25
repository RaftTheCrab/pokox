// SHL-15: Android JNI handle lifecycle and native bridge exports.
#pragma once

#include "poko/android/jni_compat.hpp"
#include "poko/studio/ui_document.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <thread>

#include "poko/client/net/game_transport.hpp"

namespace poko::android {

inline constexpr std::uint32_t kNativeAbiVersion = 1;

inline constexpr std::int32_t kJniOk = 0;
inline constexpr std::int32_t kJniErrorNull = -1;
inline constexpr std::int32_t kJniErrorInvalidConfig = -2;
inline constexpr std::int32_t kJniErrorException = -3;
inline constexpr std::int32_t kJniErrorAbiMismatch = -4;

// OD-2: join status progression, mirrored 1:1 by the Kotlin JoinState sealed
// hierarchy (JoinController maps these ints, never invents its own).
inline constexpr std::int32_t kJoinStatusIdle = 0;
inline constexpr std::int32_t kJoinStatusConnecting = 1;
inline constexpr std::int32_t kJoinStatusSigningIn = 2;
inline constexpr std::int32_t kJoinStatusJoining = 3;
inline constexpr std::int32_t kJoinStatusJoined = 4;
inline constexpr std::int32_t kJoinStatusFailed = 5;

struct NativeEngineConfig {
  std::uint32_t abi_version = kNativeAbiVersion;
  std::uint32_t width = 1280;
  std::uint32_t height = 720;
  float dpi_scale = 1.0f;
};

struct NativeEngineHandle {
  std::uint32_t magic = 0x504F4B4Fu;  // "POKO"
  std::uint32_t abi_version = kNativeAbiVersion;
  std::uint32_t width = 1280;
  std::uint32_t height = 720;
  float dpi_scale = 1.0f;
  bool paused = false;
  bool has_surface = false;
  void* native_window = nullptr;
  void* egl_state = nullptr;
  void* scene_pass = nullptr;  // R1: rhi::OpenGLESScenePass owned by the render thread path
  std::uint64_t frame_count = 0;
  std::uint64_t input_count = 0;
  std::int32_t last_input_kind = -1;
  float last_input_x = 0.0f;
  float last_input_y = 0.0f;
  poko::studio::Node ui_root;

  // OD-2: the join plane. `join_thread` runs the blocking connect → sign-in →
  // join sequence so no Java thread ever blocks on socket timeouts. The
  // thread is detached once started and signals completion through
  // `join_status`; the registry mutex guards the strings it writes.
  std::unique_ptr<poko::client::net::GameTransport> transport;
  std::thread join_thread;
  std::atomic<std::int32_t> join_status{kJoinStatusIdle};
  std::string join_error;      // guarded by registry_mutex()
  std::string packed_ticket;   // guarded by registry_mutex()
};

[[nodiscard]] jlong create_native_handle(const std::uint8_t* config_bytes,
                                         std::size_t config_len,
                                         std::int32_t* out_error = nullptr) noexcept;
void destroy_native_handle(jlong handle) noexcept;
[[nodiscard]] NativeEngineHandle* from_jlong(jlong handle) noexcept;
[[nodiscard]] std::int32_t last_jni_error() noexcept;
void set_native_ui_tree(jlong handle, poko::studio::Node root) noexcept;

// Tears down the EGL context/surface and releases the ANativeWindow held by
// `handle`, leaving it surfaceless. Called by nativeSetSurface before a new
// surface is attached and by destroy_native_handle. `handle` must be live.
void release_surface_resources(NativeEngineHandle* handle) noexcept;

}  // namespace poko::android

extern "C" {

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeCreate(
    JNIEnv* env, jclass clazz, jbyteArray config_bytes);

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeLastError(
    JNIEnv* env, jclass clazz);

JNIEXPORT void JNICALL Java_com_poko_client_PokoNativeBridge_nativeDestroy(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jboolean JNICALL Java_com_poko_client_PokoNativeBridge_nativeIsValidHandle(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeSetSurface(
    JNIEnv* env, jclass clazz, jlong handle, jobject surface);

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeFrame(
    JNIEnv* env, jclass clazz, jlong handle, jdouble dt);

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeInput(
    JNIEnv* env,
    jclass clazz,
    jlong handle,
    jint kind,
    jfloat x,
    jfloat y,
    jint button_or_key,
    jint pressed);

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeFrameCount(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeInputCount(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativePause(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeResume(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jboolean JNICALL Java_com_poko_client_PokoNativeBridge_nativeIsPaused(
    JNIEnv* env, jclass clazz, jlong handle);

JNIEXPORT jbyteArray JNICALL Java_com_poko_client_PokoNativeBridge_nativeAccessibilityTree(
    JNIEnv* env, jclass clazz, jlong handle);

// --- OD-2: join surface -------------------------------------------------
// All join state lives on the engine handle; the blocking connect → sign-in →
// join sequence runs on a native thread owned by the handle (started by
// nativeJoinStart), so no Java thread ever blocks on socket timeouts.

// Starts the join sequence. Returns 0 on failure (see nativeLastError),
// non-zero when the background join is running or already joined. A second
// start while a join is in flight is rejected with kJniErrorInvalidConfig.
JNIEXPORT jlong JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinStart(
    JNIEnv* env, jclass clazz, jlong handle, jstring endpoint, jstring id_token,
    jstring request_id, jint timeout_ms);

// Non-blocking status read: kJoinStatus* (0..5). Safe from any thread.
JNIEXPORT jint JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinStatus(
    JNIEnv* env, jclass clazz, jlong handle);

// Once joined, the ticket packed as "session|slot|version|nonce|key_hex|tick";
// null when not joined yet. Safe from any thread.
JNIEXPORT jstring JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinTicket(
    JNIEnv* env, jclass clazz, jlong handle);

// Sends one framed input (field_id, value) on the joined session.
JNIEXPORT jboolean JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinSendInput(
    JNIEnv* env, jclass clazz, jlong handle, jint field_id, jlong value);

// Stops the background thread (if still running) and tears down the
// transport. After this the handle is back to kJoinStatusIdle.
JNIEXPORT void JNICALL Java_com_poko_client_PokoNativeBridge_nativeJoinClose(
    JNIEnv* env, jclass clazz, jlong handle);

}  // extern "C"
