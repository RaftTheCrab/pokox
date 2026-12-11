# 22 — Anti-Cheat & Server Authority Deep-Dive

**Goal:** Ensure no modified client can teleport, speed-hack, spoof another player, farm automated inputs, or desync the arena.

## 1. Movement & Input Plausibility (`pokox_host` / Slice B)

Even when a client sends `Validated` field writes (`p1_x`, `p1_z`), `PkbAuthority` + `HostServer` enforce **physical plausibility** before accepting:
- **Max velocity clamp:** Server tracks `last_x, last_z, last_tick` per `client_id`. Any delta exceeding `kMaxSpeedPerTick * elapsed_ticks + kTolerance` is clamped or rejected (`ACK discarded`), preventing teleport/speed-hacks.
- **Arena bounds clamp:** Coordinates outside `[-8.0, +8.0]` m are rejected at the authority boundary.
- **Per-client slot isolation (`D22-03`):** Client `N` can only propose writes to its own slot fields (`pN_*`); attempts to write another player's fields or `ServerOwned` fields (`score`, `pokoins.*`) are dropped and counted toward abuse thresholds.

## 2. Anti-Macro / Bot Detection (`step_up_test.cpp` & `PENT-06`)

- **Input rate cap:** Peers exceeding `60` `INPUT` frames/sec or flooding `SIGNIN`/`JOIN` are rate-limited and disconnected on sustained abuse.
- **Timing & pattern heuristics:** Reuse the `step_up_test.cpp` faucet/clicker variance checks (uniform inter-arrival intervals, zero-variance bot sequences) to gate economy rewards and trigger `Step-Up` challenges.

## 3. Deterministic Replay Verification (`G2`, `MOD`)

- `HostServer` records a ring buffer of accepted `(tick, client_id, input)` tuples per session (`replay_ring`, `pokox_mod_replay_clips_test`).
- When a player scores abnormally or is reported, a moderator (or automated audit job) replays the clip through the exact same `HostRuleRunner` + `poko_physics` binary to verify the outcome deterministically.
