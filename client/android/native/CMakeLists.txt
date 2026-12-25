# D6 — native engine library for the Android shell, built through the NDK via
# Gradle's externalNativeBuild (standalone: the root CMakeLists.txt stays a
# host-only project and gains no Android branch).
#
# Produces libpoko_client.so — the name PokoNativeBridge.kt already loads —
# from the JNI bridge plus the engine runtime it consumes: the studio UI
# document library (poko_studio_ui_document in the host build) and its
# transitive dependency-free deps poko_json and poko_mute_parser/lexer. The
# renderer (DiligentCore/Vulkan) is not packaged yet; the bridge drives the
# EGL/GLES surface directly (see poko_jni_bridge.cpp).
#
# OD-2: the client Join plane compiles in as well — poko_client_control
# (SessionClient + HttpControlClient) and poko_client_transport
# (GameTransport) — over the POSIX socket headers (bionic is clean for them).
# No TLS backend is linked: TlsSocket keeps its refusing stub, which is the
# locked OD-2 decision; the smoke rides plain ws:// over adb reverse. The
# SceneDelivery Ed25519 verifier (tweetnacl_verify.c) compiles in too, so the
# release-record trust anchor is unit-testable from this build.
cmake_minimum_required(VERSION 3.22.1)
project(poko_client LANGUAGES C CXX)

set(POKOX_ROOT ${CMAKE_CURRENT_SOURCE_DIR}/../../..)

add_library(poko_client SHARED
  # SHL-15/16/17 JNI bridge (exports Java_com_poko_client_PokoNativeBridge_*)
  ${POKOX_ROOT}/client/android/jni/src/poko_jni_bridge.cpp
  # studio/shared/ui_document — same source set as the host build's
  # poko_studio_ui_document static library, plus LOC-10's a11y mapping,
  # which is header-inline in ui_android_a11y.inl.
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_document.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_layout.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_canvas.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_editor.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_binding.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_events.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_preview.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_hot_reload.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_binary.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_theme.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_strings.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_a11y.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_rtl.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_extract.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_l10n.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_focus.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_font_fallback.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_cues.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_input_settings.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_uia.cpp
  ${POKOX_ROOT}/studio/shared/ui_document/src/ui_android_a11y.cpp
  # transitive deps of poko_studio_ui_document (poko_json, poko_mute_parser)
  ${POKOX_ROOT}/engine/foundation/src/json.cpp
  ${POKOX_ROOT}/mute/src/parser/parser.cpp
  ${POKOX_ROOT}/mute/src/parser/statement.cpp
  ${POKOX_ROOT}/mute/src/parser/declaration.cpp
  ${POKOX_ROOT}/mute/src/lexer/lexer.cpp
  # OD-2: client Join plane — the same sources the host build's
  # poko_client_control + poko_client_transport static libraries compile.
  ${POKOX_ROOT}/client/windows/net/control/src/session_client.cpp
  ${POKOX_ROOT}/client/windows/net/control/src/http_control_client.cpp
  ${POKOX_ROOT}/client/windows/net/transport/src/game_transport.cpp
  # OD-2: SceneDelivery's Ed25519 verifier (verification only — see the
  # directory README; no signing capability compiles in).
  ${POKOX_ROOT}/third_party/ed25519/tweetnacl_verify.c
  # R1: Android GLES3 scene pass (mirror of VulkanScenePass), the windowed
  # GLES clear renderer it presents through, + the orbit camera the bridge
  # frames its arena with.
  ${POKOX_ROOT}/engine/rhi/src/device/opengles_scene_pass.cpp
  ${POKOX_ROOT}/engine/rhi/src/device/opengles_clear_renderer.cpp
  ${POKOX_ROOT}/engine/render/src/camera.cpp)

target_include_directories(poko_client PRIVATE
  ${POKOX_ROOT}/client/android/jni/include
  ${POKOX_ROOT}/studio/shared/ui_document/include
  ${POKOX_ROOT}/engine/foundation/include
  ${POKOX_ROOT}/engine/rhi/include
  ${POKOX_ROOT}/engine/render/include
  ${POKOX_ROOT}/mute/include
  # OD-2: the client net stack's own include roots.
  ${POKOX_ROOT}/client/windows/net/control/include
  ${POKOX_ROOT}/client/windows/net/transport/include
  ${POKOX_ROOT}/client/windows/core/entitlement/include
  ${POKOX_ROOT}/server/net/include)

target_compile_features(poko_client PRIVATE cxx_std_20)
set_target_properties(poko_client PROPERTIES CXX_EXTENSIONS OFF)

# EGL/GLESv3: the bridge's own surface path (nativeSetSurface/nativeFrame).
# android: ANativeWindow_*; log: crash breadcrumbs from the bridge.
find_library(android-lib android REQUIRED)
find_library(log-lib log REQUIRED)
target_link_libraries(poko_client PRIVATE EGL GLESv3 ${android-lib} ${log-lib})
