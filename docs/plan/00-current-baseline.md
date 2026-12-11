# 00 — Current Baseline (as of 2026-12-11)

Before planning forward work, this document records what is **actually built, fixed, and verified** on disk versus what is **not ready for real users**.

## 1. Verified Working Subsystems

| Area | Status | Evidence |
|---|---|---|
| Core engine, Mute VM, server, economy, publishing | **240/240** CTest pass | `artifacts/verify-f05-f06-full.log` (`119.32 s`) |
| SDL3 + Rust `poko_shell` bridge (`SHL-01`–`SHL-14`) | **255/255** CTest pass | `artifacts/verify-sdl-shl-255.log` (`124.22 s`) |
| Compiler & static lints (`/W4 /WX`, `cargo clippy`) | **0 warnings** | `build-wx2`, `cargo clippy --all-targets -- -D warnings` |
| AddressSanitizer (`build-verify-asan-509b2feb`) | **238/240** + 2/2 fixed re-run | `artifacts/verify-asan-full.log`, `SIM-04` (F-04) fixed |
| Unmasked WS frame guard (F-07) & fast-reconnect nonce fix (F-08) | **17/17** probe + **100/100** soak | `artifacts/soak-0f34ae74/f08-fixed-gap50.*` (`0` errors) |
| Server Mute rule execution (F-06) & Studio rule preview (F-05) | Unit-verified (`/W4 /WX` + ASan) | `pokox_host_test`, `pokox_studio_min_test` |
| Windows demo ZIP (`PokoX-Demo-0.1.1-win64.zip`) | Clean-folder launch passes | `artifacts/clean-package-run/` (`demo=0 host=0 pokox=0`) |
| Android shell (`com.poko.client`) | Smoke test passes on real phone | `aykbwsgikzheyp7x` (`tools/android/smoke.py`), 26–29 ms UI frames |

## 2. Honest Gaps Blocking Real Users Today

1. **Client window is not yet a playable multiplayer game:**
   - `pokox_demo_window.exe` runs a **local scripted loop** (`DemoLoop`) where a wireframe box moves automatically along Z.
   - It does **not** connect to `pokox_host.exe` over WebSocket (`SessionClient`), does **not** take WASD player movement, and does **not** render `assets/characters/Poko.pmes`.
2. **Client UI is not wired to the game loop:**
   - `poko_shell` (`egui` Rust staticlib) passes `SHL-01`–`SHL-14` unit tests, but `pokox_demo_window.exe` draws raw SDL geometry without presenting the `egui` UI.
   - Placeholder tabs (`Library`, `Store`, `Social`, `Exchange`, `Wallet`) make the app look unfinished instead of presenting a clean game flow.
3. **Zero-CLI friend experience missing:**
   - `pokox_host.exe` and `pokox_demo_window.exe` expect CLI flags (`--secret`, `--rule`, `--frames`), and there is no `Play.bat` / GUI Connect screen.
4. **Post-demo V1.0 gaps:**
   - **37** legacy queue rows have no codebase implementation (`GAME-10`–`15`, `PENT-01`–`07`, `MOD-05`, `FIX-01`, `FIX-08`, `AST-07`, `MUT-56`, deferred `ENG-*`).
   - **G16** (Android Slice A at 30 fps) has only shell smoke coverage, not the 3D game loop.
   - **G18** (`PENT-01`–`07`) and **TLS (`wss://`)** for public hosting are not yet in place.
