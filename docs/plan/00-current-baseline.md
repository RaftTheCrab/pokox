# 00 — Current Baseline & Gap Analysis (2026-12-11)

This document establishes the exact, verified starting state of Project Poko before executing the Dec 22 Playable Demo and V1.0 Stable plans. Every number and file path below was directly observed in this repository.

## 1. Verified Build & Test Matrix

| Build Directory | Configuration | Result | Log / Evidence |
|---|---|---|---|
| `build-verify-509b2feb` | MSVC Debug, Ninja, C++20 | **240 / 240** passed (`119.32 s`) | `artifacts/verify-f05-f06-full.log` |
| `build-win-sdl-shl` | `POKO_WITH_SDL_PLATFORM=ON`, `POKO_WITH_SHELL_BRIDGE=ON` | **255 / 255** passed (`124.22 s`) | `artifacts/verify-sdl-shl-255.log` |
| `build-wx2` | `/W4 /WX /EHsc /permissive-` | **0 warnings, 0 errors** across all targets | `build-wx2` + targeted CTest |
| `build-verify-asan-509b2feb` | `/fsanitize=address`, `ASAN_OPTIONS=detect_leaks=0` | **238 / 240** + 2/2 fixed re-run | `artifacts/verify-asan-full.log` |
| `client/windows/bridge/poko-shell` | `cargo clippy --all-targets -- -D warnings` | **0 warnings, 0 errors** | `poko_shell` lib + CLI tests |
| Soak probe (`pokox_host` + `soak_probe`) | 100 join/leave, 100 reconnect @ 50 ms, 60 s play | **0 errors** (`probe_exit=0`, `6 MB` RSS) | `artifacts/soak-0f34ae74/f08-fixed-gap50.*` |
| CPack ZIP (`PokoX-Demo-0.1.1-win64.zip`) | Clean-folder extract (`artifacts/clean-package-run/`) | `demo=0`, `host=0`, `pokox=0` | `artifacts/package-test/PokoX-Demo-0.1.1-win64.zip` |
| Physical Android (`aykbwsgikzheyp7x`) | `24117RN76G`, Android 16, `app-debug.apk` | All smoke checks passed; UI 26–29 ms | `tools/android/smoke.py` + `dumpsys gfxinfo` |

## 2. Recently Closed Blockers (F-04 through F-08)

- **F-04 (`server/economy/tests/sim_test.cpp`):** `SIM-04` 1 s timing assertion now scales to 5 s only when ASan instrumentation is active (`__SANITIZE_ADDRESS__`), eliminating false ASan failures while keeping the strict 1 s non-ASan budget.
- **F-05 (`studio/windows/scene_editor/`):** Added `SceneEditor::run_rule_preview()` so Studio-authored scenes compile and execute Mute rules (`fn tick(n: i32) -> i32`) against `WorldHostContext`.
- **F-06 (`server/host/include/poko/host/rule_runner.hpp`, `host.hpp`, `main.cpp`):** Added `HostRuleRunner` and `--rule <file>` CLI option; `HostServer::tick()` executes the Mute rule per session and updates `ServerOwned` `score` in authority snapshots.
- **F-07 (`server/host/include/poko/host/ws_host.hpp`):** Refuses unmasked client WebSocket frames per RFC 6455.
- **F-08 (`server/matchmaker/include/poko/matchmaker/allocator.hpp`, `reconnect.hpp`, `host.hpp`):** Added `salt` to `TicketSigner::issue()` and monotonic `nonce_seq` + `used_nonces_` collision avoidance in `ReconnectFlow::reconnect()`, eliminating same-second reconnect lockouts.

## 3. Critical Gap: Why It Is Not Yet User-Testable

Despite green unit tests, a real user unzipping `PokoX-Demo-0.1.1-win64.zip` today encounters a **developer test harness**, not a playable game:

1. **No player input in `pokox_demo_window.exe`:** `DemoLoop::tick()` (`client/windows/bridge/src/demo_loop.cpp:288`) overwrites the player entity's Z position with `scripted_z(s.tick)` (an automatic back-and-forth oscillation). Keyboard/WASD movement does not exist.
2. **No network multiplayer in `pokox_demo_window.exe`:** `SessionClient` (`client/windows/net/control/include/poko/client/control/session_client.hpp`) is tested by `soak_probe` and `session_client_test`, but `demo_window.cpp` never instantiates `SessionClient` and never connects to `pokox_host.exe`.
3. **Single-player demo schema:** `kDemoSchemaText` (`server/host/include/poko/host/host.hpp:71-78`) has one `cube_x` and one `cube_y` field, not per-player position fields (`p1..p4`) for visible multi-client play.
4. **Placeholder player mesh:** `demo_window.cpp` draws the player as a wireframe box (`"player has no mesh asset"`) even though `assets/characters/Poko.pmes` exists.
5. **UI not composited over the game:** `poko_shell` (`client/windows/bridge/poko-shell/src/lib.rs`) renders placeholder tabs (`Library`, `Store`, `Social`, `Exchange`, `Treasury`, `Credits`), and `demo_window.cpp` does not composite `poko_shell` meshes/textures over its SDL3 renderer.
6. **Zero-CLI launcher missing:** Friends would have to pass CLI arguments or read READMEs instead of double-clicking `Play.bat`.

## 4. Legacy Queue Audit Summary (`old/02-work-queue.md`)

Out of `313` legacy rows tracked in `artifacts/queue-audit-coverage.csv`:
- `276` rows have commits, progress bullets, or verified code/test files (`15` previously uncredited rows—`ENG-16/18/19/40/90`, `LOC-01..09`, `IDN-06`—were confirmed present with unit tests).
- `37` rows have zero codebase presence: `MUT-56`, `AST-07`, `FIX-01`, `FIX-08`, `MOD-05`, `GAME-10`–`15` (vertical slices), `PENT-01`–`07` (security pentests), and `19` deferred `ENG-*` rows. These are folded into the V1.0 plan (`04`–`08`) only where required for V1.0.
