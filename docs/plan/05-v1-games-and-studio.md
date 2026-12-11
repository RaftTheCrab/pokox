# 05 — V1.0 Games (Slice A & B), Unified Client, and Visual Studio

This spec covers **V1-01** through **V1-04**: turning the engine, physics, economy, and scene editor into complete user-facing applications.

## 1. Unified Windows Launcher & Runtime (`V1-01`)

Currently `engine/foundation/src/main.cpp` (`pokox.exe`) is a stub that prints `--version` / `--build-info` and exits, while `pokox_demo_window.exe` is a separate SDL2D executable.
- Upgrade `pokox.exe` to be the single Windows entry point:
  - Retains `--version` and `--build-info` flags (required by `pokox_build_info` and `version_integration` CTests!).
  - Default launch (no flags) opens the SDL3 + GPU (`vulkan_mesh_pass` + `vulkan_shell_ui_pass`, `SHL-11`) window with the `poko_shell` Home/Library/Play UI.
  - Integrates `client/windows/update/manifest` + `client/windows/core/patcher` check on startup.

## 2. Slice A — Poko Bakery (`V1-02`)

**Goal:** Single-player / co-op cozy progression game demonstrating `server/economy`, `G9` (offline grants zero Pokoins), and `G10` (ledger conservation).
- **Assets:** Wire `assets/sprites/bakery/` and `assets/ui/bakery/` (`oven.ui.json`, `shop.ui.json`) into `studio/shared/ui_document` (`ui_document`, `ui_binding`, `ui_events`).
- **Gameplay loop:**
  - Player bakes batches on timed/tapped ovens (`oven.ui.json`), unlocks upgrades (`shop.ui.json`), and triggers Prestige resets (`step_up_test.cpp` prestige math).
  - Online mode submits idempotent faucet/sink transactions to the server ledger; **Offline mode** runs locally with a clear `"Offline — Pokoins disabled"` badge (`G9`).

## 3. Slice B — Poko Playground (`V1-03`)

**Goal:** 20-CCU multiplayer physics arena demonstrating `G2` (cross-platform determinism), `G11` (20-CCU cap), and `G17` (recovers 5% simulated packet loss).
- **Physics & Rules:**
  - Integrate `poko_physics` (`SequentialImpulseSolver`, `character_controller`, `soft_body`) with `DemoLoop` / `HostServer` at fixed `30 Hz` ticks.
  - Expand `HostServer` schema & `HostRuleRunner` to support up to `20` concurrent players (`Matchmaker::kPlatformCcuCap = 20`) with `poko_net` XOR-FEC recovery (`xor_fec.hpp`).
- **Verification:**
  - Run a 20-client soak test with `5%` artificial packet drop and verify tick-hash parity (`G2`) and smooth recovery (`G17`).

## 4. Visual Studio Editor (`V1-04`)

**Goal:** Turn `poko_studio_min` (`studio/windows/scene_editor/`) into a usable visual creator tool.
- **UI Panels (using `ui-design` / Dear ImGui or `poko_shell`):**
  1. **Hierarchy Tree:** List entities, add/rename/delete (`place_object`, `remove_object`), undo/redo (`Ctrl+Z` / `Ctrl+Y`).
  2. **Viewport:** 3D orbit camera rendering `.pmes` entities with click-to-select & gizmo/numeric transform editing (`set_transform`).
  3. **Inspector & Rule Editor:** Assign mesh key, edit `.mute` rule source, click **Run Preview** (calls `SceneEditor::run_rule_preview()` from F-05), and show live score/errors.
  4. **Export / Publish:** One-click export to `.pkx` + `.pkb` (`export_to_directory`) and submit to `PUB-03` publish gate (`G12`).
