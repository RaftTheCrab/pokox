# 04 — Final Stable Version 1.0 Overview

**Prerequisite:** None — the December 22 playable demo milestone was skipped (deselected 2026-12-25); V1.0 work starts directly from the current tree.  
**Goal:** Ship **PokoX V1.0** across Windows x64 and Android arm64—with two complete vertical-slice games, a visual Studio editor, live auto-updating, production TLS hosting, and full Gate `G1`–`G18` sign-off.

## 1. Release Milestones (`M1`–`M4`)

| Milestone | Scope | Gates Closed |
|---|---|---|
| **M1 — Unified Client, Games & Studio** | Upgrade `pokox.exe`, finish Slice A (*Poko Bakery*) & Slice B (*Poko Playground*), ship visual Studio | `G1`, `G2`, `G6`, `G11`, `G17` |
| **M2 — Android Gameplay & Performance** | Native 3D Slice A loop in `SurfaceView`, touch controls, Release APK profiling | `G16` (30 fps on Android 11+) |
| **M3 — Production Hosting & Delivery** | `wss://` TLS proxy, Firebase Auth, live chunked updater (`PUB-01`–`09`), `MOD-05` | `G8`, `G9`, `G12`, `G13` |
| **M4 — Security Audit & RC Sign-Off** | `PENT-01`–`07` formal security + ASan fuzzing + 20-CCU loss soak | `G18` + V1.0 Release Candidate |

## 2. Target Platform Matrix

| Platform | Renderer | Packaging | Update Channel |
|---|---|---|---|
| **Windows 10/11 (x64)** | Vulkan 1.3 (or D3D12 / SDL fallback) + `poko_shell` UI | Signed installer + `CPack` ZIP | GitHub Releases delta/chunk patcher (`G8`) |
| **Android 11+ (arm64-v8a)** | GLES 3.0 / Vulkan + Compose chrome (`PokoActivity`) | Signed `.apk` / `.aab` | Sideload + version-routed manifest (`PUB-07`) |
| **Linux VPS (x86_64)** | Headless `pokox_host` | `systemd` + Caddy/Nginx TLS (`wss://`) | Rolling restart with drain window |

## 3. Non-Negotiable V1.0 Quality Bars

1. **No placeholder UI in V1.0:** Every tab visible in `poko_shell` and `PokoShellChrome` (Home, Library, Play, Settings, Studio) is backed by real data; unfinished V1.1 features (e.g., player-to-player order book v2) are hidden.
2. **All compiler/linter gates clean:** `/W4 /WX`, `cargo clippy --all-targets -- -D warnings`, AddressSanitizer (`build-verify-asan`), and Release builds all pass.
3. **Zero unverified gates:** Every gate `G1`–`G18` has an automated test or reproducible device/VPS log in `artifacts/`.

## Renderer decision (R1)

**Chosen:** `VulkanScenePass` is the v1 product 3D renderer on Windows, mirrored by a GLES3 instanced scene pass on Android arm64. The SDL `RenderGeometry` arena path in `client/windows/bridge/tools/demo_window.cpp` stays as the fallback when no GPU scene backend is created or after device loss; the selection and device-loss policy live in `engine/render/include/poko/render/v1_renderer.hpp` (`choose_v1_renderer`, `V1RendererSession`).

**Wired on Windows:** `pokox_demo_window --renderer vulkan` (`client/windows/bridge/tools/demo_window.cpp`, built with `POKO_DEMO_VULKAN` when `POKO_WITH_SDL_PLATFORM`, `POKO_WITH_VULKAN_DEMO` and `POKO_WITH_SCENE_DEMO` are on) creates its window with `SdlPlatform`/`WindowGraphicsApi::vulkan`, initialises `VulkanDiagnostics` + `VulkanClearRenderer` (depth) + `VulkanScenePass`, uploads the scene and player PMES meshes, and draws each frame through the shared mesh batcher and `draw_and_present`. Setup failure falls back to the SDL window/renderer; a lost device stops the loop through `V1RendererSession`. Verified on this workstation (`build-v1`, SDL3 + Diligent v2.5.6 + glslang 16.7.0 in `tools/glslang`): `pokox_scene` on the arena fixture reported `submitted=3 ... graphics_errors=0`, and `pokox_demo_window --renderer vulkan --frames 5 --screen play` presented 5 frames with the validation layer active and exit 0. `build-v1` needs `tools/msvc/atl-shim/atlbase.h` because the MSVC Build Tools here have no ATL component.

**Still to wire:** the Android GLES3 mirror of the scene pass (today Android has only the GLES clear renderer) and the SDL PKUI overlay on the Vulkan path (the shell UI Vulkan pass); until then Vulkan mode shows the arena and players without HUD panels and `--capture` is SDL-only.
