# 02 — Dec 22 Playable Client & Multiplayer Spec

> **STATUS (2026-12-25): DESELECTED.** The demo milestone was skipped by product decision; PokoX targets production V1.0 directly. Reference only — no queued work.

This spec covers **D22-01** through **D22-04**: turning `pokox_demo_window.exe` and `pokox_host.exe` into a real, multi-player WASD game.

## 1. Local Player Input & Movement (`D22-01`)

### 1.1 `DemoLoop` API Additions (`client/windows/bridge/include/poko/shell/demo_loop.hpp`)
- Add:
  ```cpp
  void set_player_input(float move_right, float move_forward) noexcept;
  void set_player_pose(std::uint32_t slot, math::Fixed x, math::Fixed z, math::Fixed yaw) noexcept;
  ```
- In `DemoLoop::Impl`:
  - `bool scripted_mode = true;` (default true for `DemoLoop::open()` so existing deterministic tests `poko_client_demo_determinism` and `pokox_demo_loop_test` do **not** change behavior).
  - When `set_player_input(right, forward)` is called (or `set_interactive_mode(true)`), `DemoLoop::tick()` integrates velocity at `kTickSeconds = 1/60 s` (`kMoveSpeed = 4.5 m/s`), clamps `x, z` to `[-8.0, +8.0]` meters, and writes the player's `WorldHostContext` transform instead of `scripted_z(s.tick)`.
  - Camera-relative projection in `demo_window.cpp`:
    ```cpp
    // Convert WASD (local_x, local_z) using camera yaw:
    const float sy = std::sin(cam_yaw);
    const float cy = std::cos(cam_yaw);
    const float world_dx = local_x * cy - local_z * sy;
    const float world_dz = -local_x * sy - local_z * cy;
    ```
  - Normalize `(world_dx, world_dz)` when magnitude > `1.0f` so diagonal movement is not faster than cardinal movement.

## 2. `Poko.pmes` Character Rendering (`D22-02`)

- **Asset loading:** In `demo_window.cpp`, load `assets/characters/Poko.pmes` via `poko::resource::decode_pokomesh()` alongside `arena_floor.pmes`, `goal_pad.pmes`, and `pillar.pmes`.
  - Retain wireframe fallback *only* if `Poko.pmes` is missing on disk.
- **Transform & orientation:** Rotate player mesh vertices by entity `yaw` (facing movement direction) and translate to `(x, y, z)`.
- **Multi-player tinting:** Tint each player slot (`0..3`) distinctly (e.g., Player 1 warm coral, Player 2 sky blue, Player 3 mint green, Player 4 gold) so friends immediately recognize who is who.
- **Packaging:** Add `install(FILES assets/characters/Poko.pmes DESTINATION assets/characters)` in `CMakeLists.txt`.

## 3. Multi-Player Authority Schema & Host Mapping (`D22-03`)

### 3.1 Updated `kDemoSchemaText` (`server/host/include/poko/host/host.hpp`)
Current schema only has `cube_x`, `cube_y`, `look_yaw`, `score`. Expand to support up to **4 players** per session while keeping `cube_x`/`cube_y` aliases or updating `soak_probe` / `host_test`:
```text
game poko-demo
seed 7
field p1_x int Validated bits=16 signed=true initial=0
field p1_z int Validated bits=16 signed=true initial=-524288
field p1_yaw int Trusted bits=16 signed=true initial=0
field p2_x int Validated bits=16 signed=true initial=0
field p2_z int Validated bits=16 signed=true initial=-524288
field p2_yaw int Trusted bits=16 signed=true initial=0
field p3_x int Validated bits=16 signed=true initial=0
field p3_z int Validated bits=16 signed=true initial=-524288
field p3_yaw int Trusted bits=16 signed=true initial=0
field p4_x int Validated bits=16 signed=true initial=0
field p4_z int Validated bits=16 signed=true initial=-524288
field p4_yaw int Trusted bits=16 signed=true initial=0
field score int ServerOwned bits=32 initial=0
```
*(Note: Keep `cube_x`/`cube_y` as fields 1–2 if existing `host_test` / `soak_probe` tests hardcode field IDs `1` and `2`, and assign `p1_x = 1`, `p1_z = 2` so backward compatibility is 100% preserved! Scale factor: `100` integer units = `1.0 m`, or Q16.16 `raw >> 8` so `[-8.0, +8.0] m` fits cleanly in signed 16-bit `[-32768, 32767]`.)*

### 3.2 `HostServer` Slot-to-Client Ownership
- Enforce in `HostServer::handle_game_frame()` that `client_id` `N` (`1..4`) can only write its own `(pN_x, pN_z, pN_yaw)` fields; writes to another player's fields are rejected/ignored by policy.
- In `HostServer::tick()`:
  - Sync all active `1..4` players into `session.script_world` (`kPlayerTag = 2`).
  - Run `HostRuleRunner::step(session.script_world, now_tick)` and apply returned points to `ServerOwned` `score`.
  - Write back any Mute-pushed transforms (e.g., hazard pillar knockback) to the player's authoritative position.

## 4. `SessionClient` Integration in `pokox_demo_window` (`D22-04`)

### 4.1 Client Network State Machine
```text
OfflineSolo <---> Connecting ---> SigningIn ---> Joining ---> Playing
                                                                |
                                                        (socket drop)
                                                                v
                                                          Reconnecting
                                                       (every 500ms, <=30s)
```
- **Input send rate:** Throttle `SessionClient::send_input()` to `30 Hz` (or when quantized `(x, z)` changes) so the WebSocket is never flooded.
- **Snapshot parsing:** Parse incoming `SNAP <tick> <hash> k1=v1 k2=v2 ...` from `SessionClient::poll(0)`:
  - Extract `score` (`field 13`) and active players `p1..p4` (`x, z, yaw`).
  - Remote players are smoothly interpolated toward the latest `SNAP` pose.
  - Local player uses client-side prediction with gentle reconciliation if server position differs (e.g., hazard pillar pushback).
- **Auto-Reconnect:** On `!client.connected()` while in `Playing`, store `(ticket().session_id, ticket().nonce)` and transition to `Reconnecting`, calling `connect()` + `sign_in()` + `reconnect(session_id, nonce)`.
- **Unit & Integration Tests:**
  - `pokox_host_test`: verify 2 clients write `p1_x/p1_z` and `p2_x/p2_z` independently and cannot spoof each other's fields.
  - `pokox_demo_loop_test`: verify WASD `set_player_input` moves player and clamps at arena bounds.
