# Phase 1 — Playable Multiplayer Demo (Dec 22 Milestone)

**Goal:** Give friends and family a single ZIP they can unzip and double-click to play together—no terminal commands, no placeholder tabs, and real player control.

## Current Baseline (Already Working)

- **Server (`pokox_host.exe`):** WebSocket + UDP host, fast-reconnect nonce fix (F-08), unmasked frame guard (F-07), and live Mute rule execution (`--rule`, F-06).
- **Windowed Client (`pokox_demo_window.exe`):** SDL3 window, PMES mesh loading, camera orbit/zoom, and `PokoX-Demo` CPack ZIP packaging verified in a clean folder.
- **UI Bridge (`poko_shell`):** Rust `egui` staticlib + C ABI + theme/widgets passing `SHL-01`–`SHL-14`.
- **Android Shell (`app-debug.apk`):** Installs and runs cleanly on real hardware (`aykbwsgikzheyp7x`).

## Remaining Steps to Make It a Real Game

### 1. Real Multiplayer & Player Control in `pokox_demo_window`
- Replace the scripted Z-oscillating loop with **WASD movement** + mouse camera orbit.
- Wire `SessionClient` (`client/windows/net/control`) into `pokox_demo_window` so two clients connect to `pokox_host.exe`, send movement inputs, and see each other move and score via the server's Mute rule.
- Render `assets/characters/Poko.pmes` for players instead of a wireframe box.

### 2. Clean, Minimal 3-Screen UI
- Strip/hide all unfinished storefront/social/exchange/library tabs from the demo build.
- Wire `poko_shell` over the game viewport with only the 3 screens players actually need:
  1. **Play / Connect:** Player name, server IP/port (pre-filled), and **Play** button.
  2. **In-Game HUD:** Score, connection status/ping, and controls hint (`WASD move • Mouse orbit • Esc menu`).
  3. **Pause / Reconnect:** Clean reconnect banner when a socket drops (surfacing the F-08 fix) and Leave/Quit buttons.

### 3. Zero-CLI Launch & "Friend Test"
- Add a default launch path / `Play.bat` inside `PokoX-Demo` so double-clicking opens the Connect screen directly.
- Run a 5-minute two-machine playtest against a hosted `pokox_host.exe --rule assets/rules/demo_arena_score.mute` using only the UI.

## Done When
- A friend can unzip `PokoX-Demo`, double-click to launch, type a name, click **Play**, and move around with another player while scoring in real time.
