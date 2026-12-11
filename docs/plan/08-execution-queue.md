# 08 — Active Execution Queue

This replaces `old/02-work-queue.md` for all forward work starting **2026-12-11**.

## Part 1 — December 22 Playable Demo (`D22-*`)

| ID | Task | Depends On | Key Files | Done When |
|---|---|---|---|---|
| **D22-01** | Add WASD + mouse-relative movement to `DemoLoop` / `demo_window` | — | `demo_loop.hpp`, `demo_loop.cpp`, `demo_window.cpp` | Player moves smoothly with WASD; `--frames` capture mode still passes |
| **D22-02** | Render `Poko.pmes` for players instead of wireframe box | D22-01 | `demo_window.cpp`, `CMakeLists.txt` | `Poko.pmes` renders in arena and ships in `PokoX-Demo.zip` |
| **D22-03** | Multi-player schema (`p1..p4` positions + `score`) in `HostServer` | — | `host.hpp`, `rule_runner.hpp`, `host_test.cpp` | Two clients control independent characters and see each other move |
| **D22-04** | Wire `SessionClient` + auto-reconnect into `pokox_demo_window` | D22-01, D22-03 | `demo_window.cpp`, `CMakeLists.txt` | Two windows play together via `pokox_host.exe` and recover from drops |
| **D22-05** | Add Demo Mode to `poko_shell` (3 screens only, hide unfinished tabs) | — | `poko-shell/src/lib.rs`, `poko_shell.h` | Only Connect, In-Game HUD, and Pause/Reconnect render in demo mode |
| **D22-06** | Composite `poko_shell` egui UI over `pokox_demo_window` | D22-04, D22-05 | `demo_window.cpp`, `sdl_event_bridge.hpp` | Friends can type name/IP, click **Play**, see Score/HUD, and pause |
| **D22-07** | Zero-CLI `Play.bat` + `Host-Local.bat` + updated `PokoX-Demo.zip` | D22-06 | `CMakeLists.txt`, `tools/package/` | Clean-folder double-click opens Connect screen with zero CLI flags |
| **D22-08** | Live two-machine / VPS 5-minute friend playtest | D22-07 | `server/host/deploy/` | Two real PCs play, score, and reconnect cleanly via UI only |

## Part 2 — Final Stable Version 1.0 (`V1-*`)

| ID | Task | Depends On | Key Files | Done When |
|---|---|---|---|---|
| **V1-01** | Upgrade `pokox.exe` from stub to unified Windows client | D22-08 | `engine/foundation/src/main.cpp`, `client/` | Single `pokox.exe` entry launches full client UI + GPU renderer |
| **V1-02** | Complete Slice A (*Poko Bakery*) playable loop + economy link | V1-01 | `assets/ui/bakery/`, `server/economy/` | Full Bakery loop runs; `G9` & `G10` verified end-to-end |
| **V1-03** | Complete Slice B (*Poko Playground*) 20-CCU physics + FEC | V1-01 | `engine/physics/`, `server/net/` | 20-CCU + 5% loss soak passes (`G11`, `G17`) |
| **V1-04** | Build visual Studio editor UI (`poko_studio_min` + viewport) | V1-01 | `studio/windows/scene_editor/` | Place objects, edit `.mute`, click **Play**, export `.pkx`/`.pkb` |
| **V1-05** | Wire Slice A native render loop into Android `SurfaceView` | V1-02 | `client/android/jni/`, `client/android/app/` | Real 3D Slice A runs on phone with touch controls |
| **V1-06** | Profile Release APK on Android 11+ (`G16` 30 fps gate) | V1-05 | `tools/android/`, `artifacts/android-g16/` | Sustained >= 30 fps (`p95 <= 33.3 ms`) logged on physical device |
| **V1-07** | Deploy `wss://` TLS proxy + real Firebase auth on VPS | D22-08 | `server/host/deploy/`, `server/identity/` | Production host accepts `wss://` and rejects unverified tokens |
| **V1-08** | Enable live updater/patcher & publish pipeline (`G8`, `G12`, `G13`) | V1-07 | `client/windows/update/`, `server/publishing/` | Signed release updates patch cleanly; `MOD-05` & 2-mod audit verified |
| **V1-09** | Execute `PENT-01`–`07` security & fuzzing pass (`G18`) | V1-07, V1-08 | `server/tests/security/`, `tools/verify/` | All 7 PENT rows documented & passing under ASan/soak |
| **V1-10** | Final V1.0 Release Candidate sign-off | V1-01..V1-09 | `artifacts/` | All Gates `G1`–`G18` signed off; Release builds packaged |
