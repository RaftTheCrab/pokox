# 08 — Active Execution Queue (Dec 22 → V1.0)

This queue replaces `old/02-work-queue.md` for all forward engineering work starting **2026-12-11**.

---

## Part 1 — December 22 Playable Demo (`D22-01`–`D22-08`)

| ID | Task | Deps | Files Touched | Verification |
|---|---|---|---|---|
| **D22-01** | Add WASD + camera-relative movement (`set_player_input`) to `DemoLoop` and `demo_window.cpp` | — | `client/windows/bridge/include/poko/shell/demo_loop.hpp`, `src/demo_loop.cpp`, `tools/demo_window.cpp` | `pokox_demo_loop_test` + `pokox_demo_window.exe --frames 5 --capture` pass; manual WASD moves player |
| **D22-02** | Load and render `assets/characters/Poko.pmes` for players with per-slot tinting | D22-01 | `client/windows/bridge/tools/demo_window.cpp`, `CMakeLists.txt` | `Poko.pmes` renders in `demo-window-test.png` and ships in `PokoX-Demo.zip` |
| **D22-03** | Expand `kDemoSchemaText` to 4 player slots (`p1..p4` x/z/yaw + `score`) and enforce per-client ownership in `HostServer` | — | `server/host/include/poko/host/host.hpp`, `server/host/tests/unit/host_test.cpp` | `pokox_host_test` verifies 2+ clients move independently and cannot spoof other slots |
| **D22-04** | Wire `SessionClient` + 30 Hz input send + `SNAP` interpolation + auto-reconnect into `pokox_demo_window` | D22-01, D22-03 | `client/windows/bridge/tools/demo_window.cpp`, `CMakeLists.txt` | Two `pokox_demo_window` instances connect to `pokox_host.exe`, move, score, and recover from disconnect |
| **D22-05** | Add `POKO_UI_MODE_DEMO` to `poko_shell` (`Connect`, `In-Game HUD`, `Pause/Reconnect` only; bump `POKO_SHELL_ABI_VERSION` to 7) | — | `client/windows/bridge/poko-shell/src/lib.rs`, `c_abi/poko_shell.h`, `tests/unit/c_abi_link_test.cpp` | `cargo clippy --all-targets -- -D warnings` + `SHL-01`–`SHL-14` tests pass |
| **D22-06** | Composite `poko_shell` textures & meshes over `pokox_demo_window` SDL3 renderer + forward SDL3 events | D22-04, D22-05 | `client/windows/bridge/tools/demo_window.cpp`, `CMakeLists.txt` | Interactive UI buttons (**Play Online**, **Solo Practice**, **Resume**, **Quit**) work over live 3D arena |
| **D22-07** | Add `Play.bat` + `Host-Local.bat` to `CPack` ZIP and run clean-folder test | D22-06 | `tools/package/Play.bat`, `tools/package/Host-Local.bat`, `CMakeLists.txt` | Unzipping `PokoX-Demo.zip` to clean folder and running `Play.bat` opens Connect screen with zero CLI |
| **D22-08** | Live 5-minute two-machine / VPS friend playtest (no CLI) | D22-07 | `server/host/deploy/` | Two PCs join, play, score, and reconnect cleanly purely through UI |

---

## Part 2 — Final Stable Version 1.0 (`V1-01`–`V1-10`)

| ID | Task | Deps | Files Touched | Verification |
|---|---|---|---|---|
| **V1-01** | Upgrade `pokox.exe` from stub to unified Windows client (Vulkan/SDL + `poko_shell` UI, keeping `--version`/`--build-info`) | D22-08 | `engine/foundation/src/main.cpp`, `client/windows/` | `pokox_build_info` & `version_integration` pass; `pokox.exe` launches full client |
| **V1-02** | Complete Slice A (*Poko Bakery*) playable loop + economy ledger integration (`G9`, `G10`) | V1-01 | `assets/ui/bakery/`, `server/economy/`, `studio/shared/ui_document/` | End-to-end Bakery playtest; offline grants 0 Pokoins (`G9`); conservation holds (`G10`) |
| **V1-03** | Complete Slice B (*Poko Playground*) 20-CCU physics + XOR-FEC (`G11`, `G17`) | V1-01 | `engine/physics/`, `server/net/`, `server/host/` | 20-client + 5% packet loss soak passes with deterministic tick hashes (`G2`, `G17`) |
| **V1-04** | Build visual Studio editor UI (`poko_studio_min` + tree/inspector/rule preview/publish) | V1-01 | `studio/windows/scene_editor/` | Visual Studio creates scene, runs `run_rule_preview()`, exports `.pkx`/`.pkb` |
| **V1-05** | Wire native Slice A render & fixed-timestep loop into Android `SurfaceView` + touch controls | V1-02 | `client/android/jni/src/poko_jni_bridge.cpp`, `client/android/app/` | Real 3D Slice A runs on physical phone (`aykbwsgikzheyp7x`) with touch input |
| **V1-06** | Profile Release APK on Android 11+ (`G16` >= 30 fps gate) | V1-05 | `tools/android/perf_g16.py`, `artifacts/android-g16/` | Sustained >= 30 fps (`p95 <= 33.3 ms`) logged over 60 s gameplay |
| **V1-07** | Deploy Caddy/Nginx `wss://` TLS proxy + real Firebase JWT auth on VPS | D22-08 | `server/host/deploy/`, `server/identity/`, `client/windows/net/control/` | `wss://` connection + reconnect succeeds; forged/unverified UIDs rejected |
| **V1-08** | Enable live updater/patcher (`G8`), publish gates (`G12`), and `MOD-05` + 2-mod audit (`G13`) | V1-07 | `client/windows/update/`, `server/publishing/`, `server/moderation/` | 1,000-point resume (`G8`), gate enforcement (`G12`), and 2-mod audit (`G13`) verified |
| **V1-09** | Execute formal `PENT-01`–`07` security & ASan fuzzing suite (`G18`) | V1-07, V1-08 | `server/tests/security/`, `tools/verify/` | All 7 PENT checks pass under ASan and live host |
| **V1-10** | Wire live server Economy faucets/sinks & Exchange UI (`G9`, `G10`, `G14`) | V1-02, V1-07 | `server/economy/`, `poko-shell/src/{exchange,treasury}.rs` | Bakery/Exchange sync live ledger; `1M` conservation & `100`-trader burst pass |
| **V1-11** | Complete `MOD-05` appeals, replay-clip evidence & 2-mod audit (`G13`) | V1-07, V1-08 | `server/moderation/`, `server/publishing/` | Flagged match attaches replay clip; 2-mod approval & audit log enforced |
| **V1-12** | Finalize full V1.0 UI tabs, `en`/`zh`/`ar` RTL L10n, and UIA/TalkBack (`LOC-01`–`09`) | V1-01, V1-04 | `poko-shell/`, `studio/shared/ui_document/`, `assets/strings/` | Zero dead tabs; RTL & screen-reader checks pass on Windows and Android |
| **V1-13** | Stand up full GitHub Actions CI matrix (Windows `/W4 /WX`, Linux ASan, Android Release) | V1-06, V1-09 | `.github/workflows/` | Automated PR & release-tag builds green across all 3 platforms |
| **V1-14** | Final V1.0 Release Candidate verification & gate sign-off (`G1`–`G18`) | V1-01..V1-13 | `artifacts/`, `CMakeLists.txt` | All CTest, ASan, `/W4 /WX`, `clippy`, Android, and package checks green |
