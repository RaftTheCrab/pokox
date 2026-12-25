# 01 — December 22 Playable Demo Overview

> **STATUS (2026-12-25): DESELECTED.** The demo milestone was skipped by product decision; PokoX targets production V1.0 directly (see `04-v1-stable-overview.md` and `08-execution-queue.md`). Reference only — no queued work.

**Target date:** 2026-12-22  
**Deliverable:** `PokoX-Demo-<version>-win64.zip` + one hosted `pokox_host.exe` instance.  
**Success criterion:** Two friends on separate Windows PCs unzip the folder, double-click `Play.bat`, enter their name, click **Play**, and play a real multiplayer match together with zero terminal commands.

## 1. End-to-End Architecture

```text
+-------------------------------------------------------------------+
| Windows Client: pokox_demo_window.exe                             |
|                                                                   |
|  SDL3 Window + Input (WASD, Mouse Orbit/Zoom, Resize, Text/IME)   |
|       |                                   |                       |
|       v                                   v                       |
|  SessionClient (ws://)              poko_shell (Rust egui)        |
|   - SIGNIN <name>                    - Screen 1: Play / Connect   |
|   - JOIN / RECONNECT (F-08)          - Screen 2: In-Game HUD      |
|   - INPUT <x_field> <val>            - Screen 3: Pause/Reconnect  |
|   - Poll SNAP (30 Hz)                - Tessellated RGBA + quads   |
|       |                                   |                       |
|       +---------------+-------------------+                       |
|                       v                                           |
|          SDL3 Geometry Renderer + UI Overlay Composite            |
|   (arena_floor.pmes, goal_pad.pmes, pillar.pmes, Poko.pmes x N)   |
+-------------------------------------------------------------------+
                        |  WebSocket (RFC 6455, masked, HMAC frames)
                        v
+-------------------------------------------------------------------+
| Hosted Server: pokox_host.exe --ws-port 7778 --rule demo.mute     |
|   - Identity (SIGNIN) + Matchmaker (SlotRegistry, ReconnectFlow)  |
|   - PkbAuthority (p1..p4 x/z/yaw Validated, score ServerOwned)    |
|   - HostRuleRunner executes demo_arena_score.mute at 30 Hz        |
|   - Broadcasts authoritative SNAP to all connected peers          |
+-------------------------------------------------------------------+
```

## 2. Explicit Scope & Cut List

### In Scope for Dec 22
- **WASD + Camera-relative movement** in `pokox_demo_window.exe`.
- **`Poko.pmes` character rendering** for up to 4 concurrent players in the arena.
- **Live WebSocket multiplayer** via `SessionClient` + automatic session resume (`RECONNECT`) on network blips.
- **Server-authoritative Mute scoring & hazard pushback** (`HostRuleRunner` running `demo_arena_score.mute`).
- **Clean 3-screen `poko_shell` UI** composited over the SDL3 viewport (`Connect`, `HUD`, `Pause/Reconnect`).
- **Zero-CLI `Play.bat`** (plus `Host-Local.bat` for local LAN testing) packaged in `PokoX-Demo.zip`.
- **Deterministic `--frames N --capture <img.png>` fallback** preserved so automated CTest / golden tests never break.

### Explicitly Cut for Dec 22 (Deferred to V1.0)
- Storefront, Library, Social, Exchange, Treasury, Wallet, and Credits UI tabs (hidden in Demo Mode so nothing looks half-finished).
- Visual Studio GUI (owner edits scenes via `pokox_studio_min` / `.pkx` if needed).
- Android gameplay APK (Android shell is smoke-tested; full Slice A Android loop is V1.0 `V1-05`/`V1-06`).
- Auto-updater/patcher (`PUB-*`), TLS reverse proxy (`wss://` is optional/VPS-side if desired, plain `ws://` for LAN/direct IP), and economy persistence.

## 3. Key Risks & Mitigations

| Risk | Impact | Mitigation |
|---|---|---|
| Two players overwrite each other's coordinates | Both players snap to same spot | Expand `kDemoSchemaText` to 4 player slots (`p1..p4` x/z/yaw) mapped by `client_id` (`D22-03`) |
| `SessionClient` blocking `poll()` stalls rendering | Frame drops / frozen window | Use `poll(0)` non-blocking drain in render loop; run `connect()`/`join()` cleanly with timeout guards (`D22-04`) |
| `poko_shell` RGBA atlas/mesh rendering slow in SDL3 | Low FPS on laptops | Upload `PokoTextureUpdate` once on delta into `SDL_Texture*`; draw `poko_shell_mesh` via `SDL_RenderGeometry` (`D22-06`) |
| Windows Defender / SmartScreen or missing DLLs | Friend cannot launch ZIP | Ship `SDL3.dll` + `Play.bat` at ZIP root; test on a clean folder without build tools (`D22-07`) |

## 4. Acceptance Checklist ("Done When")

- [ ] `pokox_demo_window.exe --frames 5 --capture test.png` still passes in headless/CI mode.
- [ ] Double-clicking `Play.bat` from an unzipped `PokoX-Demo.zip` opens the **Play / Connect** UI with zero terminal windows/flags required.
- [ ] Two clients on separate machines join one `pokox_host.exe`, move independently with WASD, see each other's `Poko.pmes` models, and see `score` increment when reaching `goal_pad`.
- [ ] Killing/restarting a client's Wi-Fi for 5 s triggers automatic `RECONNECT` and restores the player's seat and score without losing state.
- [ ] `240/240` core tests and `255/255` SDL+Shell tests remain green.
