# 03 — Dec 22 Minimal Finished UI & Zero-CLI Packaging

> **STATUS (2026-12-25): DESELECTED.** The demo milestone was skipped by product decision; PokoX targets production V1.0 directly. Reference only — no queued work.

This spec covers **D22-05** through **D22-07**: making the windowed client look intentional, clean, and effortless to launch.

## 1. Demo Mode in `poko_shell` (`D22-05`)

Currently `client/windows/bridge/poko-shell/src/lib.rs` renders the full storefront/social/exchange tab strip (`CREDITS_TABS` / `Library` / `Store` / `Social`). Unfinished tabs hurt first impressions.

### 1.1 C ABI Additions (`poko_shell.h`, `POKO_SHELL_ABI_VERSION = 7`)
Add minimal, explicit C ABI exports for the Demo UI:
```c
#define POKO_UI_MODE_FULL 0
#define POKO_UI_MODE_DEMO 1

#define POKO_DEMO_SCREEN_CONNECT 0
#define POKO_DEMO_SCREEN_HUD 1
#define POKO_DEMO_SCREEN_PAUSE 2
#define POKO_DEMO_SCREEN_RECONNECTING 3

typedef struct PokoDemoState {
  int32_t screen;          // POKO_DEMO_SCREEN_*
  int32_t score;
  int32_t players_online;
  int32_t ping_ms;
  int32_t connected;       // 1 = connected, 0 = offline/solo
  char status_text[128];   // NUL-free or bounded UTF-8 status/error
} PokoDemoState;

typedef struct PokoDemoAction {
  int32_t action;          // 0=none, 1=play_online, 2=play_solo, 3=resume, 4=disconnect, 5=quit
  char player_name[64];
  char server_addr[128];   // "host:port"
} PokoDemoAction;

int32_t poko_shell_set_ui_mode(PokoShell* shell, int32_t mode);
int32_t poko_shell_set_demo_state(PokoShell* shell, const PokoDemoState* state);
int32_t poko_shell_poll_demo_action(PokoShell* shell, PokoDemoAction* out_action);
```
- Update `poko_shell_create` ABI version check to `POKO_SHELL_ABI_VERSION == 7` and update `c_abi_link_test.cpp` (`SHL-01`).
- Keep `POKO_UI_MODE_FULL` as the default so all existing `SHL-02`–`SHL-14` tests continue to pass unchanged.

## 2. The 3 Demo Screens (`D22-05`)

All 3 screens use the existing **Classic 2008 bevel/gloss** widget tokens (`theme.rs`, `widgets.rs` — `PokoGlossPanel`, `PokoBevelButton`) for a cohesive, finished look:

1. **Screen 1 — `Connect` (Centered card over the live rotating 3D arena):**
   - Header: **PokoX Arena**
   - Input: **Name** (default `"Player"`, max 32 chars)
   - Input: **Server** (default `"127.0.0.1:7778"`, editable for LAN/VPS IP)
   - Primary bevel button: **Play Online** (`action = 1`)
   - Secondary bevel button: **Solo Practice** (`action = 2`)
   - Error label (shown only when `status_text` is non-empty, e.g. `"Could not reach server — check IP/port"`).
2. **Screen 2 — `In-Game HUD` (Transparent, non-blocking overlay):**
   - Top-left gloss pill: `Score: <N>   Players: <M>`
   - Top-right gloss pill: `Online (<ping> ms)` or `Solo Practice`
   - Bottom-center subtle pill: `WASD Move  •  Drag Mouse Orbit  •  Scroll Zoom  •  Esc Menu`
   - **Important:** When `screen == POKO_DEMO_SCREEN_HUD`, mouse drags/scrolls outside HUD pills pass directly through to the 3D camera controller!
3. **Screen 3 — `Pause` / `Reconnecting`:**
   - On `Esc`: centered gloss panel with **Resume**, **Disconnect**, **Quit**.
   - On socket drop: top/center banner `"Connection lost — reconnecting..."` with **Cancel / Leave** button.

## 3. Compositing `poko_shell` inside `pokox_demo_window` (`D22-06`)

- Link `pokox_demo_window` against `poko_shell` (when `POKO_WITH_SHELL_BRIDGE=ON`).
- On startup:
  - Create `PokoShell*` via `poko_shell_create(POKO_SHELL_ABI_VERSION, &shell)`.
  - Call `poko_shell_set_ui_mode(shell, POKO_UI_MODE_DEMO)`.
- Per frame:
  1. Forward SDL3 events via `sdl_event_bridge` (`SHL-09/10`) to `poko_shell_push_event()`.
  2. Call `poko_shell_set_demo_state(shell, &state)` + `poko_shell_frame(...)`.
  3. Drain `poko_shell_texture_delta(...)` and upload/update `SDL_Texture*` (RGBA8, `SDL_TEXTUREACCESS_STATIC` or `STREAMING`, `SDL_BLENDMODE_BLEND`).
  4. Drain `poko_shell_mesh(...)` (`PMES` / 6-float vertex layout: `x, y, u, v, r, g, b, a` or `poko_shell_mesh` format) and draw over the 3D arena via `SDL_RenderGeometry()`.
  5. Poll `poko_shell_poll_demo_action()` and trigger `SessionClient::connect/join` or `OfflineSolo` or `Quit`.

## 4. Zero-CLI Launchers & Clean-Folder Test (`D22-07`)

- Create `tools/package/Play.bat`:
  ```bat
  @echo off
  cd /d "%~dp0"
  start "" pokox_demo_window.exe
  ```
- Create `tools/package/Host-Local.bat`:
  ```bat
  @echo off
  cd /d "%~dp0"
  pokox_host.exe --port 7777 --ws-port 7778 --tick-hz 30 --rule assets\rules\demo_arena_score.mute --secret demo-local-secret
  ```
- Install both `.bat` files and `assets/characters/Poko.pmes` in `CMakeLists.txt`.
- Rebuild `PokoX-Demo.zip`, unzip to a clean directory, and verify double-clicking `Play.bat` launches directly into the Connect screen.
