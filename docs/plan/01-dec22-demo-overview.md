# 01 — December 22 Playable Demo Overview

**Target date:** 2026-12-22  
**Audience:** Friends & family on Windows PCs.  
**Core shift from legacy plan:** Stop treating unit-test harnesses as "demo-ready." Ship **one cohesive, playable Windows multiplayer arena** with a **finished-looking 3-screen UI** and **zero terminal commands** for players.

## 1. What Friends Can Do on Dec 22

1. **Unzip & double-click** `Play.bat` (or `pokox_demo_window.exe`) from `PokoX-Demo.zip`—no Visual Studio, no Python, no CLI flags.
2. **See a clean Connect screen** (Player Name, Server Address pre-filled to the hosted server, **Play** button).
3. **Play together in real time:**
   - Move their `Poko.pmes` character with **WASD**, orbit/zoom the camera with the **mouse**, and see other connected players in the arena.
   - Score points when reaching `goal_pad` and get pushed back by the hazard `pillar`, driven authoritatively by `pokox_host.exe --rule assets/rules/demo_arena_score.mute`.
4. **Survive network blips:** If Wi-Fi drops briefly, the client automatically reconnects via `SessionClient::reconnect()` (F-08 fix) and shows a clean status banner.

## 2. Explicit Cut List (Do NOT Build Before Dec 22)

- **Cut from Demo UI:** Store, Social, Exchange, Wallet, Library, Marketplace, Settings-bloat, and Studio tabs. Unfinished tabs make the demo look broken; hide them behind a compile/runtime demo profile.
- **Cut from Demo Scope:** Android client (ship Windows ZIP first), full visual Studio editor (use `pokox_studio_min` + `assets/scenes/arena_demo.pkx` for owner scene edits), patcher/auto-updater, and moderation/economy ledgers.

## 3. End-to-End Architecture

```text
[Friend A: pokox_demo_window.exe] --ws:// (or wss://)--> [Hosted VPS: pokox_host.exe]
   - SDL3 window + camera + Poko.pmes                       - Identity (SIGNIN) + Matchmaker (JOIN/RECONNECT)
   - WASD input -> SessionClient::send_input()              - PkbAuthority (cube_x, cube_y, score)
   - SNAP -> interpolates/draws local + remote players      - HostRuleRunner runs demo_arena_score.mute
   - Minimal 3-screen egui UI overlay                       - Broadcasts authoritative SNAP at 30 Hz
```

## 4. Acceptance ("Done When")

- [ ] Two Windows PCs (or two separate sessions on LAN/VPS) join the same `pokox_host.exe` purely through the UI.
- [ ] Both players move with WASD, see `Poko.pmes` models (not wireframe boxes), and see `score` update from the server's Mute rule.
- [ ] Disconnecting one client's network for <30 s and restoring it resumes the seat cleanly with a UI status indicator.
- [ ] Clean-folder ZIP test passes with zero missing DLLs or asset path errors.
