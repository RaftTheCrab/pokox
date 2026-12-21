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
cmake_minimum_required(VERSION 3.22.1)
project(poko_client LANGUAGES CXX)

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
  ${POKOX_ROOT}/mute/src/lexer/lexer.cpp)

target_include_directories(poko_client PRIVATE
  ${POKOX_ROOT}/client/android/jni/include
  ${POKOX_ROOT}/studio/shared/ui_document/include
  ${POKOX_ROOT}/engine/foundation/include
  ${POKOX_ROOT}/mute/include)

target_compile_features(poko_client PRIVATE cxx_std_20)
set_target_properties(poko_client PROPERTIES CXX_EXTENSIONS OFF)

# EGL/GLESv3: the bridge's own surface path (nativeSetSurface/nativeFrame).
# android: ANativeWindow_*; log: crash breadcrumbs from the bridge.
find_library(android-lib android REQUIRED)
find_library(log-lib log REQUIRED)
target_link_libraries(poko_client PRIVATE EGL GLESv3 ${android-lib} ${log-lib})
