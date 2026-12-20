# Renderer — frame-graph skeleton

ENG-06 adds a dependency-free, CPU-only graph in `include/poko/render/framegraph/` and `src/framegraph/`. This is not a GPU resource manager. The ENG-08 Vulkan triangle demo invokes an RHI draw-and-present callback as a graph pass; the existing Vulkan/OpenGL clear demos are not routed through it.

## Use

Register named passes with logical resources read or written, optionally explicit predecessor pass names, and a callback. Names are case-sensitive. Registration order need not be dependency order:

```cpp
#include "poko/render/framegraph/frame_graph.hpp"
using namespace poko::render;
FrameGraph graph;
// Check each returned status in production code.
(void)graph.add_pass({"draw", {"color"}, {}, {}, [] { /* consume color */ }});
(void)graph.add_pass({"prepare", {}, {"color"}, {}, [] { /* produce color */ }});
const auto plan = graph.compile(); // order: prepare, draw; does not run callbacks
if (plan.error == FrameGraphError::none) {
  const auto result = graph.execute(); // revalidates, then runs callbacks
  // Inspect result.error and result.completed.
}
```

A resource without a writer must be declared with `import_resource`. All readers of a written resource run after its sole writer, including if that name is imported; model input and output versions with different names when needed. Each logical name has at most one writer. Multiple writers, same-pass read/write, repeated declarations, missing producers, duplicate pass names, missing callbacks, unknown predecessor names and dependency cycles are rejected before *any* callback runs. Explicit predecessor and resource edges can overlap without creating duplicate dependencies. Independent ready passes are chosen by registration order.

`compile` returns the planned names without execution. `execute` validates afresh and runs one callback at a time; it stops on the first exception, reports `callback_failed` and the number of callbacks that completed. Previous side effects cannot be rolled back. Build/compile allocations may throw. The graph is single-threaded: graph and callback captures must remain alive through execution, and callbacks must not destroy the graph. Mutation, compile or nested execution during a callback returns `busy`. `clear` resets the graph outside execution.

## Build and verify

The static target `poko_framegraph` is part of the default build; `pokox_framegraph_tests` is registered when `BUILD_TESTING=ON`. No SDL or Diligent dependency is required.

```sh
cmake -S . -B build -DBUILD_TESTING=ON
cmake --build build --parallel 2
ctest --test-dir build --output-on-failure
python3 engine/render/tests/unit/check_framegraph_mutations.py --cxx c++
```

## Boundaries

The graph itself does not create or version real textures/buffers, derive barriers, track read-write/present states, pool transient resources, submit GPU commands, manage RHI lifetimes, parallelize passes or recover from device loss. The triangle demonstration invokes the RHI inside a callback rather than providing a general graph-to-GPU executor. These remain future work. The current strict single-writer rule rejects even explicitly ordered multiple writes rather than guessing version semantics. See `../../docs/plan/old/eng-progress.md#eng06-progress`.

## ENG-07: build-time SPIR-V

Sample GLSL vertex and fragment shaders live in `shaders/`. Shader compilation is opt-in and requires a separately installed **host** `glslangValidator` or `glslang` executable. It is not bundled or downloaded. For example, using CMake 3.28+:

```sh
cmake -S . -B build-shaders -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DPOKO_WITH_SHADER_ARTIFACTS=ON \
  -DPOKO_GLSLANG_EXECUTABLE=/absolute/path/to/glslangValidator
cmake --build build-shaders --parallel 2
ctest --test-dir build-shaders --output-on-failure
```

If the executable option is omitted, CMake searches the host PATH. The target `pokox_shaders` builds `shaders/<configuration>/triangle.vert.spv` and `triangle.frag.spv` under the build directory, targeting Vulkan 1.1. For multi-configuration generators, supply `--config Debug` to the build and `-C Debug` to CTest. Choose a host executable when cross-compiling; it must run on the machine performing the build.

Source, build-rule, compiler executable and selected tool identity changes trigger rebuilding. When the compilation rule runs and fails, it removes the old artifact rather than leaving stale output. A build system can fail before the rule runs (for example, if an input is missing), so consume outputs only after a successful build. Includes are unsupported until transitive dependency tracking is implemented. The build checks only the basic SPIR-V header/size, not full module semantics. Compiler versions are not pinned by this project, so outputs may vary across installations.

ENG-08 loads these sample artifacts in the experimental Vulkan triangle demo described below. General shader-interface reflection, runtime shader management and OpenGL/ES shader translation are not included. See `../../docs/plan/old/eng-progress.md#eng07-progress` and `../../docs/plan/old/eng-progress.md#eng08-progress`.

## ENG-08: Vulkan triangle through the frame graph

This default-off desktop demo requires SDL3 with Vulkan support, the pinned Diligent Vulkan backend and a runnable host glslang compiler. On a configured host with SDL3 and Vulkan SDK dependencies:

```sh
cmake -S . -B build-triangle -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DPOKO_WITH_SDL_PLATFORM=ON -DPOKO_WITH_VULKAN_DEMO=ON \
  -DPOKO_WITH_SHADER_ARTIFACTS=ON -DPOKO_WITH_TRIANGLE_DEMO=ON \
  -DPOKO_GLSLANG_EXECUTABLE=/absolute/path/to/glslangValidator
cmake --build build-triangle --parallel 2
ctest --test-dir build-triangle --output-on-failure
./build-triangle/pokox_triangle --vertex ./build-triangle/shaders/Debug/triangle.vert.spv \
  --fragment ./build-triangle/shaders/Debug/triangle.frag.spv --frames 120
```

For Windows/MSVC using the project's vcpkg setup (not yet verified on MSVC):

```powershell
cmake -S . -B build-triangle -G "Visual Studio 17 2022" -A x64 `
  "-DCMAKE_TOOLCHAIN_FILE=$env:VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" `
  -DVCPKG_TARGET_TRIPLET=x64-windows -DBUILD_TESTING=ON `
  -DPOKO_WITH_SDL_PLATFORM=ON -DPOKO_WITH_VULKAN_DEMO=ON `
  -DPOKO_WITH_SHADER_ARTIFACTS=ON -DPOKO_WITH_TRIANGLE_DEMO=ON `
  "-DPOKO_GLSLANG_EXECUTABLE=$env:VULKAN_SDK/Bin/glslangValidator.exe"
cmake --build build-triangle --config Debug --parallel 2
ctest --test-dir build-triangle -C Debug --output-on-failure
.\build-triangle\Debug\pokox_triangle.exe `
  --vertex .\build-triangle\shaders\Debug\triangle.vert.spv `
  --fragment .\build-triangle\shaders\Debug\triangle.frag.spv --frames 120
```

Ensure SDL3 and the Vulkan loader are available at runtime. Use `--adapter INDEX` when a known Vulkan adapter needs explicit selection; the actual index depends on the machine. Omit `--frames` for an interactive run. Validation is requested by default; `--no-validation` explicitly disables it for diagnostic runs and is not validation evidence. Only use SPIR-V produced by a successful shader build. Loading checks size and magic, not full SPIR-V validity.

The demo registers one forward pass whose callback clears, draws and presents. The graph tracks the logical color name only; the RHI owns the real backbuffer, its transitions and presentation. This triangle path has no depth attachment. The separate ENG-09 depth prototype is described below; a general resource-graph executor, OpenGL/ES fallback, device-loss handling and target-device acceptance remain future work. See `../../docs/plan/old/eng-progress.md#eng08-progress` for evidence and Linux/X11 visual-test prerequisites.

## ENG-09: experimental depth test

In an existing build configured as in the Vulkan triangle section above, enable the separate depth target, rebuild, and pass the matching depth shaders:

```sh
cmake -S . -B build-triangle -DPOKO_WITH_DEPTH_DEMO=ON
cmake --build build-triangle --parallel 2
ctest --test-dir build-triangle --output-on-failure
./build-triangle/pokox_depth --vertex ./build-triangle/shaders/Debug/depth.vert.spv \
  --fragment ./build-triangle/shaders/Debug/depth.frag.spv --frames 120
```

For an existing Windows multi-configuration build:

```powershell
cmake -S . -B build-triangle -DPOKO_WITH_DEPTH_DEMO=ON
cmake --build build-triangle --config Debug --parallel 2
ctest --test-dir build-triangle -C Debug --output-on-failure
.\build-triangle\Debug\pokox_depth.exe `
  --vertex .\build-triangle\shaders\Debug\depth.vert.spv `
  --fragment .\build-triangle\shaders\Debug\depth.frag.spv --frames 120
```

The red near triangle is submitted before the green far triangle; red should remain in front in the overlap. Add `--show-no-depth` as an intentional control: green should then overwrite the overlap. Omit `--frames` to interactively resize the window. Select a device with `--adapter INDEX` if needed. Vulkan validation is requested by default; `--no-validation` disables it and is not validation-layer evidence. The demonstration requires a supported D32 float depth attachment and has no format fallback. Linux software Vulkan has been checked; Windows hardware and validation layers remain to be verified. `../../docs/plan/old/eng-progress.md#eng09-progress` describes limits and evidence.

## ENG-10: per-frame uniform-buffer demo

In an existing build configured for the Vulkan triangle above, turn on the uniform demo and use its matching shaders:

```sh
cmake -S . -B build-triangle -DPOKO_WITH_UNIFORM_DEMO=ON
cmake --build build-triangle --parallel 2
ctest --test-dir build-triangle --output-on-failure
./build-triangle/pokox_uniform --vertex ./build-triangle/shaders/Debug/uniform.vert.spv \
  --fragment ./build-triangle/shaders/Debug/uniform.frag.spv --frames 120
```

For an existing Windows/MSVC multi-configuration build:

```powershell
cmake -S . -B build-triangle -DPOKO_WITH_UNIFORM_DEMO=ON
cmake --build build-triangle --config Debug --parallel 2
ctest --test-dir build-triangle -C Debug --output-on-failure
.\build-triangle\Debug\pokox_uniform.exe `
  --vertex .\build-triangle\shaders\Debug\uniform.vert.spv `
  --fragment .\build-triangle\shaders\Debug\uniform.frag.spv
```

The near triangle continuously cycles red and blue and remains in front of a green triangle. Omit `--frames` for an interactive run; 120 frames may end before a complete color cycle. Use `--adapter INDEX` for a specific Vulkan adapter. Validation is requested by default and requires installed validation layers; `--no-validation` disables it and is not validation evidence. The demo requires D32 float depth support and uses a dynamic per-frame color buffer; it does not implement a general renderer resource allocator. To run the optional visual test, use an isolated Linux/X11 display with ImageMagick `import`, Pillow and a working Vulkan ICD:

```sh
python3 engine/render/tests/integration/test_uniform_x11_visual.py \
  --exe ./build-triangle/pokox_uniform \
  --vertex ./build-triangle/shaders/Debug/uniform.vert.spv \
  --fragment ./build-triangle/shaders/Debug/uniform.frag.spv \
  --screenshot-red ./uniform-red.png --screenshot-blue ./uniform-blue.png
```

The script manipulates windows and explicitly disables validation; do not run it on a shared desktop. See `../../docs/plan/old/eng-progress.md#eng10-progress` for evidence and remaining limitations.

## ENG-11: ImGui pass in the frame graph

`POKO_WITH_IMGUI_DEMO=ON` builds `pokox_imgui_demo`. The demo needs `POKO_WITH_SDL_PLATFORM=ON`, `POKO_WITH_VULKAN_DEMO=ON` and `POKO_WITH_SHADER_ARTIFACTS=ON` (configure fails without the last two), a findable `imgui` package, and `POKO_DEBUG=ON`, which compiles the ImGui paths in and builds the `imgui.vert`/`imgui.frag` SPIR-V artifacts. A two-node frame graph runs a CPU `ui imgui` pass (`NewFrame`, demo window, `Render`) before a `forward frame` pass that composites the triangle scene and the ImGui draw data inside one presented frame.

```sh
cmake -S . -B build-imgui -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON \
  -DPOKO_WITH_SDL_PLATFORM=ON -DPOKO_WITH_VULKAN_DEMO=ON \
  -DPOKO_WITH_SHADER_ARTIFACTS=ON -DPOKO_WITH_IMGUI_DEMO=ON \
  -DPOKO_DEBUG=ON \
  -DPOKO_GLSLANG_EXECUTABLE=/absolute/path/to/glslangValidator
cmake --build build-imgui --parallel 2
ctest --test-dir build-imgui --output-on-failure
./build-imgui/pokox_imgui_demo \
  --vertex ./build-imgui/shaders/Debug/triangle.vert.spv \
  --fragment ./build-imgui/shaders/Debug/triangle.frag.spv \
  --imgui-vertex ./build-imgui/shaders/Debug/imgui.vert.spv \
  --imgui-fragment ./build-imgui/shaders/Debug/imgui.frag.spv --adapter 0
```

For Visual Studio, start from the Windows/MSVC triangle block above, swap `POKO_WITH_TRIANGLE_DEMO=ON` for `POKO_WITH_IMGUI_DEMO=ON`, add `POKO_DEBUG=ON`, and run `.\build-imgui\Debug\pokox_imgui_demo.exe` with `shaders\Debug\` artifact paths. `ctest` registers `pokox_imgui_demo_missing_shader`, `pokox_imgui_demo_bad_args` and `pokox_imgui_demo_inputs` (plus the same three for the strip build, below). The input test rejects bad arguments, unreadable shaders and malformed SPIR-V before any window exists, so it runs headless; do not run the demo command itself on a shared desktop.

Input comes from SDL for this window only. The pointer position and five buttons are sampled from `SDL_GetMouseState` each frame, and the pointer is parked off-screen with buttons released while another window has mouse focus. Wheel, focus gained/lost, modifier state and UTF-8 text arrive through events; SDL text input is enabled only while `ImGui::GetIO().WantTextInput` is set. Keyboard events are mapped from a fixed scancode set — letters, digits, `Enter`/keypad `Enter`, `Escape`, `Backspace`, `Delete`, `Tab`, the four arrows, `Home`, `End`, `Page Up`, `Page Down` — so function keys and punctuation are not ImGui keys. The F1 toggle is read separately from `SDL_GetKeyboardState`. `io.DisplaySize` is the logical window size and `io.DisplayFramebufferScale` the per-axis framebuffer/logical ratio, so resize and DPI scaling need no second font atlas.

The pass draws `ImGui::GetDrawData()` into an already-acquired target: it does not acquire, clear or present, it is bound to the first render device it sees, and it leaves its pipeline, vertex/index buffers, viewport and last scissor bound, so it must be the last pass in the frame or followed by an explicit state reset. Only the font atlas texture is supported: a command referencing any other `ImTextureID` fails instead of binding an arbitrary texture, and draw callbacks other than `ImDrawCallback_ResetRenderState` are rejected. `RendererHasTextures` (per-frame font/texture rebuild), multi-viewport, general texture binding and non-Vulkan backends are not implemented. See `../../docs/plan/old/eng-progress.md#eng11-progress`.

Exit codes and diagnostics: `2` for a rejected argument, an unreadable or malformed shader artifact, or a `--frames N` run that presented fewer than `N` frames; `1` for an SDL, diagnostics, frame-graph, ImGui or cleanup failure — stderr names the stage, for example `ImGui frame failed (stage 1)`, `Vulkan setup failed (stage 2)` or `Vulkan cleanup failed` — and whenever the closing `POKO_IMGUI_RESULT` line reports a nonzero `graphics_errors`. That line also carries `submitted`, `validation_requested`, `graphics_warnings`, `cpu_ms`, `gpu_ms` and `gpu_available`; without a GPU timing sample `gpu_ms` is `0.00` and `gpu_available=false`. A minimised window reports `not_drawable` and the loop waits instead of presenting until it can draw again.

## ENG-12: ImGui F1 toggle and release strip

With `POKO_DEBUG=ON`, the demo panel in the `pokox_imgui_demo` window toggles with **F1** (edge-triggered via `SDL_GetKeyboardState` while the window has keyboard focus). Hiding it still runs an empty ImGui frame, so no stale draw data is presented. With `POKO_DEBUG=OFF` every ImGui path is compiled out — `vulkan_imgui_pass.cpp` is excluded, `imgui::imgui` is not linked, the shader artifacts are not built, and the demo runs the scene-only frame graph — so release binaries carry no ImGui symbols. A `POKO_DEBUG=ON` configuration also builds `pokox_imgui_demo_strip`, the same demo compiled with `POKO_DEBUG=0`, so both paths can be diffed from one tree:

```sh
./build-imgui/pokox_imgui_demo_strip \
  --vertex ./build-imgui/shaders/Debug/triangle.vert.spv \
  --fragment ./build-imgui/shaders/Debug/triangle.frag.spv --frames 1
```

See `../../docs/plan/old/eng-progress.md#eng12-progress`.

## ENG-21: Directional light prototype

Rebuild the `pokox_cube` target and shader artifacts together. Run `pokox_cube --light 0 0 1` to set a world-space direction from the surface toward the light; left/right arrows rotate it live. Left-drag orbits the camera and the wheel zooms. Zero or non-finite directions are rejected. The default direction is approximately `(0.4, 0.7, 0.6)`, with a fixed ambient component.

The Vulkan-only prototype assumes identity model transforms and does not provide shadows or a material system. Software-Vulkan evidence, audit findings and outstanding target-device gates are in `../../docs/plan/old/eng01-eng21-audit-2026-11-22.md`.

## ENG-22: Lit-cube golden (opt-in)

`POKO_WITH_CUBE_GOLDEN=ON` registers a real Vulkan screenshot comparison on Linux/X11. It is byte-exact and specific to the pinned llvmpipe software stack, not a universal GPU golden. `pokox_cube --golden-view` fixes the camera and disables interactive orbit/light changes for capture. See `../../docs/plan/old/eng-progress.md#eng22-progress` for setup, verification, deliberate updates and open CI/platform gates.

## P4 D4: scene render wiring (`pokox_scene`)

`poko_scene_render` (`scene_render_builder.hpp/.cpp`) is the fixed-point-to-float
boundary: it walks `scene::World` mesh entities, converts Q16.16
`WorldTransform`s to column-major model mat4s, maps `AssetTable` mesh keys to
upload ids, derives culling bounds, and emits `RenderMeshItem`s for
`build_instanced_mesh_batches`. Nothing in `poko_scene` converts to float —
the conversion lives only here, outside every determinism hash path
(presentation isolation). The frame graph hosts the pass callback exactly as
`pokox_cube` does; there is no resource-graph executor and no material system.

`pokox_scene` (`POKO_WITH_SCENE_DEMO=ON`) loads a `.pkx` scene plus PMES
meshes, uploads them through `VulkanMeshPass::set_mesh`, and draws instanced
batches in one cleared frame. Verification is tiered (see
`../rhi/README.md` for the hardware-gate discipline):

- **Logic tier** (dependency-free CI): `pokox_scene_render_builder_test` —
  conversion, asset-key mapping, hierarchy and batcher hand-off.
- **Smoke tier** (`POKO_WITH_SCENE_GOLDEN=ON`, Linux/X11): `pokox_scene_smoke`
  runs the render headless for N frames on a Vulkan-capable adapter and
  asserts exit 0, N presented frames, and zero captured diagnostics errors —
  no pixel comparison. In CI this runs under `xvfb-run` on the pinned
  `ubuntu-24.04` image with `mesa-vulkan-drivers` (lavapipe).
- **Pixel tier**: `pokox_scene_golden` compares a SHA-256 of the raw captured
  pixels against `tests/fixtures/golden/scene_two_meshes_llvmpipe.sha256`,
  generated on the pinned software stack (regenerate with `--capture` after a
  deliberate renderer change; pixel-hash, not byte-exact PNG).
- **Hardware acceptance stays the documented manual gate**: every CI run
  records `visual_output_verified: false`.
