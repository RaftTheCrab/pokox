# 03 — Dec 22 Minimal Finished UI & Zero-CLI Packaging

**Goal:** Eliminate every half-baked placeholder tab and present a crisp, intentional 3-screen UI over the live 3D arena—so friends feel like they opened a real game.

## 1. Strip Placeholder Chrome for the Demo Profile

Currently `poko-shell/src/lib.rs` renders tabs for `Library`, `Store`, `Social`, `Exchange`, `Treasury`, `Credits`.
- Add a clean **Demo Mode** (e.g., `POKO_THEME_CLASSIC` / `poko_shell_set_demo_mode(shell, true)` or a dedicated `DemoScreen` state in `poko_shell`) that hides all unfinished marketplace/social tabs.
- Keep the polished **Classic 2008 bevel/gloss** widget styling (`widgets.rs`, `theme.rs`)—that visual identity already looks intentional and cohesive!

## 2. The 3 Screens Players Need

1. **Connect / Title Overlay (over the live orbiting arena background):**
   - Title: **PokoX Arena**
   - Text field: **Player Name** (default: `"Player"` or OS username)
   - Text field: **Server** (default: `"127.0.0.1:7778"` or hosted VPS IP)
   - Primary button: **Play** (and a secondary **Solo Practice** button to play offline locally)
   - Inline error banner if connection fails (clear message, no raw error codes).
2. **In-Game HUD (lightweight, non-intrusive):**
   - Top-left pill: **Score** + **Players Online**
   - Top-right pill: **Connected** / **Ping** indicator
   - Bottom-center subtle hint: `WASD Move  •  Drag Mouse Orbit  •  Scroll Zoom  •  Esc Menu`
3. **Pause / Reconnect Overlay (`Esc` or connection blip):**
   - If disconnected: `"Connection lost — reconnecting..."` with live retry status; falls back to **Rejoin** if >30 s window expires.
   - If paused: **Resume**, **Disconnect**, **Quit**.

## 3. Render `poko_shell` UI inside `pokox_demo_window`

- Ensure `pokox_demo_window` forwards SDL3 events through `sdl_event_bridge` (`SHL-09/10`) to `poko_shell`, calls `poko_shell_frame` + `poko_shell_mesh` + `poko_shell_textures`, and composites the tessellated `egui` quads + font atlas over the SDL3 scene renderer each frame.
- Verify CJK/UTF-8 player names and DPI scaling (`SHL-14`) work cleanly.

## 4. Zero-CLI Packaging & VPS Deploy Script

- Add `Play.bat` (launches `pokox_demo_window.exe` with zero arguments, opening directly on the **Play / Connect** screen) and `Host-Local.bat` (for LAN testing: `pokox_host.exe --ws-port 7778 --rule assets/rules/demo_arena_score.mute --secret demo-local`).
- Update `CMakeLists.txt` `install()` rules to include `Play.bat`, `Host-Local.bat`, and `assets/characters/Poko.pmes`.
- Test the final `PokoX-Demo-0.1.1-win64.zip` on a clean folder (and a second PC if available) with zero terminal interaction.
