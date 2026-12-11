# 05 — V1.0 Games (Slice A & B) and Visual Studio

## 1. Vertical Slice Games (`GAME-10`–`GAME-15`)

The legacy queue defined two flagship slices; for V1.0, both must be playable end-to-end (not just unit tests):

- **Slice A — Poko Bakery (Single-player / Co-op Economy Showcase):**
  - Uses the bakery sprite/UI assets already in `assets/sprites/bakery/` and `assets/ui/bakery/` (`oven.ui.json`, `shop.ui.json`).
  - Connects gameplay actions (baking, upgrades, prestige) to the verified `server/economy` ledger & faucets/sinks (`G10` conservation).
  - Offline play continues to grant zero Pokoins (`G9`).
- **Slice B — Poko Playground (20-CCU Multiplayer Physics Arena):**
  - Expands the Dec 22 arena with full fixed-point physics (`poko_physics` + soft-body/character controller), multiple hazards/goals, and **20-CCU** slot capacity (`G11`, `G17`).
  - Uses `poko_net` FEC (`pokox_net_xor_fec_test` path) to recover cleanly under 5% packet loss.

## 2. Visual Studio Editor (`studio/windows/`)

Currently `poko_studio_min` is a C++ library + CLI with `SceneEditor::run_rule_preview()` (F-05). For V1.0:
- Build the windowed **Poko Studio** UI (Dear ImGui / `poko_shell` viewport):
  - **Scene Tree & Inspector:** Select, place, move/rotate/scale entities (`place_object`, `set_transform`, `remove_object`, Undo/Redo).
  - **Rule Editor & Live Play/Stop Preview:** Edit `.mute` rules, click **Play** to run `run_rule_preview` live in the viewport, and inspect errors inline.
  - **One-Click Package/Publish:** Export `.pkx` + `.pkb` + `.mute` and submit through the `PUB-03` publish gate.

## 3. Engine & Asset Polish (Only What V1.0 Needs)

- Complete **GPU Vulkan/D3D12 mesh + UI pass** in the main client (`pokox.exe` upgraded from stub to the real unified Windows launcher/runtime, replacing standalone `pokox_demo_window.exe`).
- Close any needed deferred engine items (`AST-07` audio/asset import if used by Slice A/B; `MUT-56` if needed by Slice A/B scripts).
