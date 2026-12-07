cmake_minimum_required(VERSION 3.28)
project(PokoX LANGUAGES CXX)

# Project-wide C++20: per-target cxx_std_20 features miss test/fault targets
# and the VS generator then defaults them to C++14.
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# A dependency-free executable verifies the compiler and generator first.
# Opt in to resolving and compiling against the vcpkg libraries separately.
option(POKO_WITH_DEPENDENCIES "Enable vcpkg dependency smoke test" OFF)
option(POKO_MUTE_EXHAUSTIVE_TESTS "Enable slow exhaustive Mute integer audit" OFF)
option(POKO_MUTE_X11_INTERACTION_TESTS "Enable synthetic X11 Mute console integration tests" OFF)
option(POKO_WITH_SDL_PLATFORM "Build the SDL3 platform and window demo" OFF)
option(POKO_WITH_VULKAN_DEMO "Build experimental Diligent/Vulkan clear seed" OFF)
option(POKO_WITH_FALLBACK_DEMO "Build experimental Vulkan/OpenGL fallback demo" OFF)
option(POKO_WITH_SHADER_ARTIFACTS "Compile sample GLSL to SPIR-V using a host glslang tool" OFF)
option(POKO_WITH_TRIANGLE_DEMO "Build experimental Vulkan frame-graph triangle demo" OFF)
option(POKO_WITH_DEPTH_DEMO "Build experimental Vulkan depth-test demo" OFF)
option(POKO_WITH_UNIFORM_DEMO "Build experimental Vulkan per-frame uniform demo" OFF)
option(POKO_WITH_IMGUI_DEMO "Build experimental Vulkan ImGui frame-graph demo" OFF)
option(POKO_WITH_CUBE_DEMO "Build experimental Vulkan mesh cube demo" OFF)
option(POKO_WITH_CUBE_GOLDEN "Enable pinned Linux software-Vulkan screenshot test" OFF)
option(POKO_IMGUI "Compile the ImGui feature path (UI integration comes later)" OFF)
option(POKO_D3D12 "Enable D3D12 where the Windows SDK is available" OFF)
option(POKO_DEBUG "Compile debug-only feature paths" OFF)
option(POKO_SOFT_BODY "Enable visual soft-body and cloth physics" ON)
option(POKO_STRICT_WARNINGS "Enable broad project diagnostics (CI analysis)" OFF)
include(CTest)

# CMAKE_COMPILE_WARNING_AS_ERROR only promotes diagnostics the compiler already
# emits. The analysis workflow enables this opt-in set to discover code-quality
# defects across every project target in one dependency-free Linux/GCC build.
# It is deliberately GNU-only: PokoX CI has one supported build platform now.
if(POKO_STRICT_WARNINGS)
  if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    message(FATAL_ERROR "POKO_STRICT_WARNINGS currently supports GCC only")
  endif()
  add_compile_options(
    -Wall -Wextra -Wpedantic
    -Wshadow -Wconversion -Wsign-conversion
    -Wformat=2 -Wundef -Wcast-align=strict
    -Wcast-qual -Wdouble-promotion -Wduplicated-cond
    -Wduplicated-branches -Wlogical-op -Wnull-dereference
    -Wold-style-cast -Woverloaded-virtual -Wnon-virtual-dtor
    -Wimplicit-fallthrough=5 -Wmissing-declarations
    -Wredundant-decls -Wswitch-enum -Wuseless-cast)
endif()

if(POKO_MUTE_X11_INTERACTION_TESTS AND (NOT BUILD_TESTING OR NOT POKO_WITH_IMGUI_DEMO OR NOT POKO_DEBUG OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"))
  message(FATAL_ERROR "POKO_MUTE_X11_INTERACTION_TESTS requires Linux, BUILD_TESTING, POKO_WITH_IMGUI_DEMO and POKO_DEBUG")
endif()

if(POKO_WITH_CUBE_GOLDEN AND (NOT POKO_WITH_CUBE_DEMO OR NOT BUILD_TESTING OR NOT CMAKE_SYSTEM_NAME STREQUAL "Linux"))
  message(FATAL_ERROR "POKO_WITH_CUBE_GOLDEN requires Linux, BUILD_TESTING and POKO_WITH_CUBE_DEMO")
endif()

if((POKO_WITH_TRIANGLE_DEMO OR POKO_WITH_DEPTH_DEMO OR POKO_WITH_UNIFORM_DEMO OR POKO_WITH_IMGUI_DEMO OR POKO_WITH_CUBE_DEMO) AND (NOT POKO_WITH_VULKAN_DEMO OR NOT POKO_WITH_SHADER_ARTIFACTS))
  message(FATAL_ERROR "Triangle/depth/uniform/imgui/cube demos require POKO_WITH_VULKAN_DEMO=ON and POKO_WITH_SHADER_ARTIFACTS=ON")
endif()
if(POKO_WITH_FALLBACK_DEMO AND NOT POKO_WITH_VULKAN_DEMO)
  message(FATAL_ERROR "POKO_WITH_FALLBACK_DEMO requires POKO_WITH_VULKAN_DEMO=ON and POKO_WITH_SDL_PLATFORM=ON")
endif()
if(POKO_WITH_VULKAN_DEMO AND NOT POKO_WITH_SDL_PLATFORM)
  message(FATAL_ERROR "POKO_WITH_VULKAN_DEMO requires POKO_WITH_SDL_PLATFORM=ON")
endif()
if(POKO_WITH_VULKAN_DEMO AND (ANDROID OR APPLE OR EMSCRIPTEN))
  message(FATAL_ERROR "The clear demo is desktop Windows/Linux-X11 only; Android activity/lifecycle packaging remains future work")
endif()

# MSVC's debug STL heap-allocates an iterator-debugging proxy for every
# string/vector construction, so noexcept APIs terminate on an injected
# bad_alloc (see pokox_config_allocation_test). Level 0 keeps _DEBUG checks
# (RTC, asserts) without container proxies; it must apply to every TU so STL
# layouts stay consistent. It is only possible when no prebuilt C++
# dependency (Catch2/imgui/spdlog from vcpkg) is linked: those binaries are
# compiled at the default level and mixing levels fails LNK2038.
if(MSVC AND NOT POKO_WITH_DEPENDENCIES)
  add_compile_definitions(_ITERATOR_DEBUG_LEVEL=0)
endif()

if(POKO_D3D12)
  if(NOT WIN32 OR MINGW)
    message(FATAL_ERROR "POKO_D3D12 requires a supported Windows SDK toolchain; MinGW/MSYS2 is not supported")
  endif()
  include(CheckCXXSourceCompiles)
  check_cxx_source_compiles("#include <d3d12.h>\n#include <dxgi.h>\n#include <d3dcompiler.h>\nint main() { return 0; }" POKO_HAS_D3D12_SDK)
  if(NOT POKO_HAS_D3D12_SDK)
    message(FATAL_ERROR "POKO_D3D12=ON requires Windows SDK headers d3d12.h, dxgi.h and d3dcompiler.h")
  endif()
endif()

add_library(poko_build_options INTERFACE)
target_include_directories(poko_build_options INTERFACE engine/foundation/include)
target_compile_definitions(poko_build_options INTERFACE
  POKO_IMGUI=$<BOOL:${POKO_IMGUI}>
  POKO_D3D12=$<BOOL:${POKO_D3D12}>
  POKO_DEBUG=$<BOOL:${POKO_DEBUG}>
  POKO_SOFT_BODY=$<BOOL:${POKO_SOFT_BODY}>)

# Always check Git at build time; only rewrite the header when its value changes.
find_package(Git QUIET)
set(POKO_GENERATED_INCLUDE_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
set(POKO_VERSION_HEADER "${POKO_GENERATED_INCLUDE_DIR}/poko/build_version.hpp")
add_custom_target(poko_version_header
  COMMAND "${CMAKE_COMMAND}"
    "-DPOKO_SOURCE_DIR:PATH=${CMAKE_CURRENT_SOURCE_DIR}"
    "-DPOKO_VERSION_HEADER:FILEPATH=${POKO_VERSION_HEADER}"
    "-DPOKO_GIT_EXECUTABLE:FILEPATH=${GIT_EXECUTABLE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/tools/version/cmake/generate_version.cmake"
  BYPRODUCTS "${POKO_VERSION_HEADER}"
  VERBATIM)

add_executable(pokox engine/foundation/src/main.cpp)
add_dependencies(pokox poko_version_header)
target_include_directories(pokox PRIVATE "${POKO_GENERATED_INCLUDE_DIR}")
target_link_libraries(pokox PRIVATE poko_build_options)
target_compile_features(pokox PRIVATE cxx_std_20)
set_target_properties(pokox PROPERTIES CXX_EXTENSIONS OFF)
# The remainder of this file is unchanged from the parent commit.
include(${CMAKE_CURRENT_LIST_DIR}/cmake/PokoTargets.cmake)
