# 02 — Dec 22 Playable Client & Multiplayer Wiring

**Target files:**
- `client/windows/bridge/tools/demo_window.cpp`
- `client/windows/bridge/include/poko/shell/demo_loop.hpp`
- `client/windows/bridge/src/demo_loop.cpp`
- `server/host/include/poko/host/host.hpp` (if multi-player position fields are needed)
- `server/host/include/poko/host/rule_runner.hpp`

## 1. Replace Scripted Loop with WASD Player Control

Currently `DemoLoop::tick()` overwrites the player Z coordinate with `scripted_z(s.tick)`.
- Add `DemoLoop::set_player_input(float move_x, float move_z)` (converted to `math::Fixed` step deltas).
- In `demo_window.cpp`, poll SDL3 keyboard state (`W/A/S/D` and Arrow keys) relative to the camera's `yaw` so pressing `W` moves forward in the camera direction.
- Clamp player position inside the arena bounds (`[-8.0, +8.0]` meters).
- Keep `--scripted` (or `--frames N`) mode intact so deterministic CTest / golden captures continue to work unchanged!

## 2. Render `Poko.pmes` Instead of a Wireframe Box

Currently `demo_window.cpp` draws the floor, goal pad, and pillars as shaded `.pmes` meshes, while the player is drawn as a wireframe box (`"player has no mesh asset"`).
- Load `assets/characters/Poko.pmes` (already present in the repo) into the `AssetTable` / mesh cache.
- Install `assets/characters/Poko.pmes` in `CMakeLists.txt` `install(...)` rules so it ships in `PokoX-Demo.zip`.
- Render each player entity with `Poko.pmes` oriented by their `yaw`.

## 3. Wire `SessionClient` Multiplayer into `pokox_demo_window`

- Link `pokox_demo_window` against `poko_client_control`.
- Add a lightweight network state machine inside `demo_window.cpp`:
  - `offline_local` (fallback / `--frames` capture mode)
  - `connecting` → `SIGNIN <name>` → `JOIN <req_id>`
  - `playing`:
    - Send `INPUT 1 <x_scaled>` and `INPUT 2 <z_scaled>` (inside 16-bit signed `Validated` range, e.g. `100` units = `1.0 m`, or `[-800, 800]` for `[-8.0, +8.0] m`) at tick rate when input changes.
    - Poll `SessionClient::poll(0)` each frame to receive `SNAP` updates (`score`, player positions) and reflect them in the rendered world.
  - `reconnecting`: on socket drop, retry `SessionClient::reconnect(session_id, nonce)` with backoff (exercising the F-08 fix).

## 4. Multi-Player Visibility on `pokox_host`

Verify whether `kDemoSchemaText` (`cube_x`, `cube_y`, `look_yaw`, `score`) needs per-slot/per-player position fields (e.g. `p1_x`, `p1_z`, `p2_x`, `p2_z` or a 4-player schema) so Friend A and Friend B each control their *own* character and see *each other* move, rather than overwriting the same `cube_x`/`cube_y`.
- Update `kDemoSchemaText` (or ship `assets/scenes/arena_demo.pkb`) with `p1_x/z`, `p2_x/z` (or up to 4 players) + `score`, and map each joined `client_id` to its slot's fields in `HostServer`.
