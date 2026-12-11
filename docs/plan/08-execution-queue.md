# 08 — Active Execution Queue (AI-Executable Specification)

This queue replaces `old/02-work-queue.md` for all forward work starting **2026-12-11**.  
Every AI agent picking up a row **must** follow [`13-v1-agent-protocol-and-boundaries.md`](13-v1-agent-protocol-and-boundaries.md).

---

## Part 1 — December 22 Playable Demo (`D22-01`–`D22-08`)

### `D22-01` — WASD + Camera-Relative Player Movement
- **Lane:** A (`client/windows/bridge/`) | **Depends On:** —
- **Files:** `client/windows/bridge/include/poko/shell/demo_loop.hpp`, `src/demo_loop.cpp`, `tools/demo_window.cpp`
- **Invariants:** Preserve deterministic `scripted_mode = true` default when `set_player_input()` is not used (`poko_client_demo_determinism` and `pokox_demo_loop_test` must remain byte-identical). Clamp arena coordinates to `[-8.0, +8.0]` m; normalize diagonal input.
- **Verify:** `ctest --test-dir build-win-sdl-shl -C Debug -R "poko_client_demo_determinism|pokox_demo_loop_test"` + `pokox_demo_window.exe --frames 5 --capture artifacts/d22-01.png`.

### `D22-02` — Render `Poko.pmes` for Players
- **Lane:** A + Coordinator | **Depends On:** `D22-01`
- **Files:** `client/windows/bridge/tools/demo_window.cpp`, `CMakeLists.txt`
- **Invariants:** Decode `assets/characters/Poko.pmes` via `poko::resource::decode_pokomesh()`; retain wireframe fallback only if file missing; apply per-slot color tint (`0..3`) and entity `yaw`.
- **Verify:** `pokox_demo_window.exe --frames 5 --capture artifacts/d22-02.png` + `cpack` clean-folder extract includes `assets/characters/Poko.pmes`.

### `D22-03` — 4-Player Authority Schema & Slot Ownership
- **Lane:** B (`server/host/`) | **Depends On:** —
- **Files:** `server/host/include/poko/host/host.hpp`, `server/host/tests/unit/host_test.cpp`
- **Invariants:** Keep field IDs `1` (`p1_x`/`cube_x`) and `2` (`p1_z`/`cube_y`) backward-compatible for `soak_probe` & existing tests; add `p2..p4` (`x, z, yaw`) + `score` (`ServerOwned`). Client `N` may only mutate slot `N` fields.
- **Verify:** `pokox_host_test` under `build-wx2` (`/W4 /WX`) and `build-verify-asan-509b2feb` (ASan) + `run-soak-0f34ae74.ps1` (`0` errors).

### `D22-04` — `SessionClient` Multiplayer & Auto-Reconnect in `pokox_demo_window`
- **Lane:** A (`client/windows/bridge/`) | **Depends On:** `D22-01`, `D22-03`
- **Files:** `client/windows/bridge/tools/demo_window.cpp`, `CMakeLists.txt`
- **Invariants:** Never block render thread (`poll(0)` only); throttle `send_input()` to `30 Hz`; on socket drop in `Playing`, retry `SessionClient::reconnect(session_id, nonce)` using F-08 single-use nonce rotation.
- **Verify:** Two `pokox_demo_window.exe` instances connect to `pokox_host.exe --rule assets/rules/demo_arena_score.mute`, move independently, and score.

### `D22-05` — `poko_shell` Demo Mode (3-Screen Minimal UI)
- **Lane:** A (`client/windows/bridge/poko-shell/`) | **Depends On:** —
- **Files:** `client/windows/bridge/poko-shell/src/lib.rs`, `c_abi/poko_shell.h`, `tests/unit/c_abi_link_test.cpp`
- **Invariants:** Bump `POKO_SHELL_ABI_VERSION` to `7`; keep `POKO_UI_MODE_FULL` as default so `SHL-02`–`SHL-14` pass unchanged. In `POKO_UI_MODE_DEMO`, render **only** `Connect`, `In-Game HUD`, and `Pause/Reconnect` using `Classic` bevel/gloss widgets.
- **Verify:** `cargo clippy --manifest-path client/windows/bridge/poko-shell/Cargo.toml --all-targets -- -D warnings` + `ctest -R "shell_|c_abi"`.

### `D22-06` — Composite `poko_shell` UI over `pokox_demo_window`
- **Lane:** A (`client/windows/bridge/`) | **Depends On:** `D22-04`, `D22-05`
- **Files:** `client/windows/bridge/tools/demo_window.cpp`, `CMakeLists.txt`
- **Invariants:** Forward SDL3 events via `sdl_event_bridge`; pass non-HUD mouse drags through to 3D camera; upload `PokoTextureUpdate` deltas to `SDL_Texture*` without per-frame allocation leaks.
- **Verify:** Interactive launch shows **Connect** card; **Play Online**, **Solo Practice**, **Pause**, and **Quit** all work.

### `D22-07` — Zero-CLI Launchers & Clean-Folder ZIP Verification
- **Lane:** Coordinator | **Depends On:** `D22-06`
- **Files:** `tools/package/Play.bat`, `tools/package/Host-Local.bat`, `CMakeLists.txt`
- **Invariants:** Clean extracted ZIP (`PokoX-Demo.zip`) must launch `Play.bat` with zero env vars, zero VC++ tools, and zero CLI args.
- **Verify:** `cpack` + extract to `artifacts/clean-package-run/` + run `Play.bat` / `pokox_demo_window.exe --frames 5`.

### `D22-08` — Live Two-Machine / VPS Playtest
- **Lane:** Coordinator | **Depends On:** `D22-07`
- **Files:** `server/host/deploy/`
- **Invariants:** Play for 5+ minutes across 2 machines using UI only; test 1 disconnect/reconnect cycle.
- **Verify:** Playtest log saved in `artifacts/dec22-playtest.md`.

---

## Part 2 — Final Stable Version 1.0 (`V1-01`–`V1-14`)

### `V1-01` — Unified `pokox.exe` Windows Client
- **Lane:** C + A | **Depends On:** `D22-08`
- **Files:** `engine/foundation/src/main.cpp`, `client/windows/`
- **Invariants:** Keep `--version` and `--build-info` CLI behavior intact (`pokox_build_info`, `version_integration`). Default launch opens unified Vulkan/SDL3 + `poko_shell` UI.
- **Verify:** `ctest -R "pokox_build_info|version_integration|shell_vulkan_ui_pass"` + interactive launch of `pokox.exe`.

### `V1-02` — Slice A (*Poko Bakery*) Playable Loop
- **Lane:** C + B | **Depends On:** `V1-01`
- **Files:** `assets/ui/bakery/`, `studio/shared/ui_document/`, `server/economy/`
- **Invariants:** Offline play grants `0` Pokoins (`G9`); online grants use idempotent server `Transaction` (`G10`).
- **Verify:** `pokox_bakery_screens_test`, `pokox_client_offline_mode_test`, `pokox_economy_ledger_conservation_test`.

### `V1-03` — Slice B (*Poko Playground*) 20-CCU Physics + XOR-FEC
- **Lane:** C + B | **Depends On:** `V1-01`
- **Files:** `engine/physics/`, `server/net/`, `server/host/`
- **Invariants:** Fixed-point determinism (`G2`); strict `20`-CCU platform cap (`G11`); XOR-FEC recovery under `5%` packet loss (`G17`).
- **Verify:** 20-client loss soak (`G17`) + `pokox_character_controller_test` + `pokox_net_xor_fec_test`.

### `V1-04` — Visual Studio Editor UI
- **Lane:** C (`studio/windows/`) | **Depends On:** `V1-01`
- **Files:** `studio/windows/scene_editor/`
- **Invariants:** Built on `SceneEditor` (`run_rule_preview()`, undo/redo, deterministic `.pkx`/`.pkb` export).
- **Verify:** `pokox_studio_min_test` + interactive create/preview/export smoke.

### `V1-05` — Android Native Slice A Loop & Touch Controls
- **Lane:** D (`client/android/`) | **Depends On:** `V1-02`
- **Files:** `client/android/jni/src/poko_jni_bridge.cpp`, `client/android/app/`
- **Invariants:** Fixed-timestep simulation decoupled from render thread; private native handle hidden from accessibility (`tools/android/smoke.py`).
- **Verify:** `pokox_android_jni_handle_test`, `pokox_android_compose_surface_test`, `pokox_android_lifecycle_test`, `tools/android/smoke.py`.

### `V1-06` — Android Release Profiling & Gate `G16` (30 fps)
- **Lane:** D (`client/android/`) | **Depends On:** `V1-05`
- **Files:** `tools/android/perf_g16.py`, `artifacts/android-g16/`
- **Invariants:** Measure **Release** APK (`assembleRelease`) over 60 s active gameplay on physical Android 11+ device (`>= 30 fps`, `p95 <= 33.3 ms`, `0` ANRs).
- **Verify:** `python tools/android/perf_g16.py` passes and logs evidence to `artifacts/android-g16/`.

### `V1-07` — Production VPS (`wss://`) & Firebase JWT Auth
- **Lane:** B (`server/`) | **Depends On:** `D22-08`
- **Files:** `server/host/deploy/`, `server/identity/`, `client/windows/net/control/`
- **Invariants:** Reject unverified/forged tokens in production; secrets in `0600` env file; TLS terminated cleanly before `--ws-port`.
- **Verify:** Live `wss://` connect + reconnect + forged-token refusal test.

### `V1-08` — Live Patcher (`G8`) & Publish Gates (`G12`)
- **Lane:** B + A | **Depends On:** `V1-07`
- **Files:** `client/windows/update/`, `client/windows/core/patcher/`, `server/publishing/`
- **Invariants:** 1,000-point chunk resume (`G8`); cryptographic signature check before apply; `PUB-03` publish gate cannot be bypassed (`G12`).
- **Verify:** `pokox_client_chunk_cache_test`, `pokox_client_patcher_test`, `pokox_publishing_publish_gate_test`, `pokox_publishing_delta_patch_test`.

### `V1-09` — Formal Security Pass (`PENT-01`–`07` → `G18`)
- **Lane:** B (`server/tests/security/`) | **Depends On:** `V1-07`, `V1-08`, `SEC-01`, `SEC-02`
- **Files:** `server/tests/security/`, `tools/verify/`
- **Invariants:** All 7 PENT domains (`28-pentest-playbook-and-anti-hack.md`) tested under ASan & live host with `0` sanitizer/exploit failures.
- **Verify:** `pokox_red_team_suite` + extended PENT harness under ASan.

### `SEC-01` — Anti-DDoS, Slowloris, Pre-Auth Drop & Rate-Limit Suite
- **Lane:** B + Backend (`server/host/`, `backend/workers/ratelimit/`) | **Depends On:** `BE-02`
- **Files:** `server/host/include/poko/host/ws_host.hpp`, `host.hpp`, `backend/workers/ratelimit/`, `backend/tests/load/`
- **Invariants:** `5 s` WS handshake deadline, `kMaxPeersPerIp`, zero-amplification pre-auth drops, queue dedup, and `429` Valkey rate limits (`27-anti-ddos-and-edge-defense.md`).
- **Verify:** `500`-socket Slowloris + `10,000 pkt/s` garbage flood + `50 req/s` rate-limit tests pass under ASan with flat RSS.

### `SEC-02` — 7-Domain Pentest & Parser Fuzzing Harness (`PENT-01`–`07`)
- **Lane:** B + C + Web (`server/tests/security/`, `tools/verify/`) | **Depends On:** `V1-08`, `WEB-06`
- **Files:** `server/tests/security/`, `mute/tests/`, `engine/resource/tests/`, `tools/verify/`
- **Invariants:** Cover all 7 domains in `28-pentest-playbook-and-anti-hack.md` (network/framing, auth/tickets, Mute VM + `.pkx`/`.pmes`/`.ktx2` fuzzing, economy races, OWASP web, supply chain, SSRF/secrets).
- **Verify:** `10,000+` fuzz iterations under ASan/UBSan + OWASP scan + `pokox_red_team_suite` pass; report saved in `artifacts/pentest-v1/`.

### `V1-10` — Live Economy Faucets/Sinks & Exchange UI (`G9`, `G10`, `G14`)
- **Lane:** B + A | **Depends On:** `V1-02`, `V1-07`
- **Files:** `server/economy/`, `client/windows/bridge/poko-shell/src/{exchange,treasury}.rs`
- **Invariants:** Idempotent `idem_key` per transaction; `1M`-tx conservation (`G10`); `100`-trader atomic exchange (`G14`).
- **Verify:** `pokox_economy_ledger_conservation_test`, `pokox_economy_trade_trust_test`, `pokox_economy_sim_test`.

### `V1-11` — `MOD-05` Appeals, Replay Clips & 2-Mod Audit (`G13`)
- **Lane:** B (`server/moderation/`) | **Depends On:** `V1-07`, `V1-08`
- **Files:** `server/moderation/`, `server/publishing/`
- **Invariants:** Single moderator cannot act alone on high-impact actions (`G13`); audit log is append-only; deterministic replay clips attached to reports.
- **Verify:** `pokox_mod_game_trust_test`, `pokox_mod_replay_clips_test`, `pokox_publish_release_registry_test`.

### `V1-12` — Full V1.0 UI, `en`/`zh`/`ar` RTL L10n & UIA/TalkBack (`LOC-01`–`09`)
- **Lane:** A + C + D | **Depends On:** `V1-01`, `V1-04`
- **Files:** `client/windows/bridge/poko-shell/`, `studio/shared/ui_document/`, `assets/strings/`
- **Invariants:** Zero placeholder tabs; RTL layout mirroring for `ar`; screen-reader accessibility via `ui_uia_win32` & Android `contentDescription`.
- **Verify:** `pokox_ui_l10n_test`, `pokox_ui_rtl_test`, `pokox_ui_uia_test`, `pokox_ui_android_a11y_test`.

### `V1-13` — Full GitHub Actions CI Matrix
- **Lane:** Coordinator | **Depends On:** `V1-06`, `V1-09`
- **Files:** `.github/workflows/`
- **Invariants:** Windows (`/W4 /WX` + CTest + `clippy` + `CPack`), Linux (ASan + `pokox_host`), Android (`assembleRelease` + unit tests).
- **Verify:** Green CI run on PR and release tag.

### `V1-14` — V1.0 Release Candidate Sign-Off (`G1`–`G18`)
- **Lane:** Coordinator | **Depends On:** `V1-01`–`V1-13`, `V1-15`–`V1-19`, `BE-01`–`BE-06`, `SEC-01`–`SEC-02`
- **Files:** `artifacts/`, `CMakeLists.txt`
- **Invariants:** Every gate `G1`–`G18` has fresh, post-edit evidence in `artifacts/` per [`14-v1-release-and-ops-runbook.md`](14-v1-release-and-ops-runbook.md).
- **Verify:** Release artifacts built, clean-folder tested, and signed off.

---

## Part 2B — Backend Control Plane, Storage & Infra (`BE-01`–`BE-06`)

### `BE-01` — Postgres (`0001`–`0006`) + Valkey + R2 Storage Adapters
- **Lane:** Backend (`backend/storage/`) | **Depends On:** `D22-08`
- **Files:** `backend/storage/postgres/`, `backend/storage/valkey/`, `backend/storage/r2/`, `backend/storage/d1/`
- **Invariants:** `migrate.sh` idempotent; `SERIALIZABLE` ledger with unique `idem_key` (`G10`); immutable `audit_events` (`0005_audit_immutable.sql`, `G13`); R2 bundles content-addressed.
- **Verify:** `backend/tests/integration/` passes against real Postgres 18.6 + Valkey + local R2.

### `BE-02` — Edge Gateway, Rate Limiter & Auth Worker (`workers/edge`, `ratelimit`, `auth`)
- **Lane:** Backend (`backend/workers/`) | **Depends On:** `BE-01`
- **Files:** `backend/workers/edge/`, `backend/workers/ratelimit/`, `backend/workers/auth/`
- **Invariants:** Verify Firebase JWT `aud`/`iss`/`exp` + Valkey revocation; enforce per-IP/user rate limits (`24-backend-control-plane-and-workers.md`); strict CSP/HSTS headers.
- **Verify:** `pytest backend/workers/auth/tests` + rate-limit `429` & forged-JWT integration tests pass.

### `BE-03` — Matchmaker Control Worker (`workers/match`, `control`) & Cold-Slot `wake` Job
- **Lane:** Backend (`backend/workers/`, `backend/jobs/`) | **Depends On:** `BE-02`
- **Files:** `backend/workers/match/`, `backend/workers/control/`, `backend/jobs/wake/`
- **Invariants:** Enforce `kPlatformCcuCap = 20` (`G11`); issue `30 s` HMAC tickets (`TicketSigner`) + single-use nonces (`F-08`); ignore slot-reported player counts on `/dev/slot/heartbeat`.
- **Verify:** `1,000 req/s` `allocate` load test + `cold_start` wake test (`< 10 s`) pass.

### `BE-04` — Economy, Publishing & Moderation Workers (`workers/economy`, `publishing`, `moderation`)
- **Lane:** Backend (`backend/workers/`) | **Depends On:** `BE-01`, `BE-02`
- **Files:** `backend/workers/economy/`, `backend/workers/publishing/`, `backend/workers/moderation/`
- **Invariants:** Require `Idempotency-Key` on economy mutations (`G10`); enforce Ed25519 manifest signing (`G12`) and 2-moderator approval (`G13`).
- **Verify:** `pytest` compliance gates (`test_economy_legal_gate.py`, `test_takedown_gate.py`, `test_moderation_gate.py`) + Postgres integration pass.

### `BE-05` — Background Cron Jobs (`reconcile`, `r_compute`, `replay_flush`, `gdpr_erasure`, `backups`)
- **Lane:** Backend (`backend/jobs/`) | **Depends On:** `BE-01`, `BE-04`
- **Files:** `backend/jobs/reconcile/`, `backend/jobs/r_compute/`, `backend/jobs/replay_flush/`, `backend/jobs/gdpr_erasure/`, `backend/jobs/backups/`
- **Invariants:** `reconcile` alerts `sev0` on any non-zero ledger diff; `gdpr_erasure` anonymizes PII while preserving `SUM(delta) == 0` (`25-backend-storage-and-jobs.md`).
- **Verify:** `pytest backend/jobs/gdpr_erasure/tests/test_gdpr_erasure.py` + backup restore conservation drill pass.

### `BE-06` — Backend IaC (`docker`, `k8s`/`edgegap`, `terraform`, `tls`) & Chaos/Load Suite
- **Lane:** Backend (`backend/infra/`, `backend/observability/`, `backend/tests/`) | **Depends On:** `BE-03`, `BE-05`
- **Files:** `backend/infra/`, `backend/observability/`, `backend/tests/load/`, `backend/tests/chaos/`
- **Invariants:** Non-root containers, `0600` secrets, `wss://` TLS termination, `sev0`–`sev3` alerts wired (`26-backend-infra-chaos-and-load.md`).
- **Verify:** Staging Terraform apply + `tests/load/` + `tests/chaos/` (`cold_start`, `failover`, `outage`) pass.

### `V1-15` — Presentation Audio, Character Animation & Game Feel
- **Lane:** C (`engine/audio/`, `engine/animation/`) | **Depends On:** `V1-01`
- **Files:** `engine/audio/`, `engine/animation/`, `client/windows/bridge/`
- **Invariants:** Presentation-only (`18-audio-animation-and-polish.md`); zero mutation of `WorldHostContext` or tick hashes (`G2`). Audio buffer caps `<= 16 MB`, max `8` concurrent voices/tick.
- **Verify:** Audio/animation unit tests pass + `poko_client_demo_determinism` remains unchanged.

### `V1-16` — Production Observability, Crash Reporting & Alerts
- **Lane:** B + Coordinator | **Depends On:** `V1-07`
- **Files:** `engine/foundation/crash_report`, `server/host/`, `server/host/deploy/`
- **Invariants:** Zero PII, JWTs, or secrets in logs (`19-observability-telemetry-and-incident-response.md`); alert thresholds wired for tick budget, CCU, and conservation diff.
- **Verify:** `pokox_crash_report_test` + staging log/alert drill passes.

### `V1-17` — Legal, Privacy Deletion & `NOTICE.txt` Compliance
- **Lane:** B + Web + Coordinator | **Depends On:** `V1-08`, `WEB-03`
- **Files:** `NOTICE.txt`, `server/identity/`, `web/`
- **Invariants:** Account deletion anonymizes `user_id` while preserving double-entry ledger conservation (`20-legal-privacy-and-compliance.md`); `NOTICE.txt` ships in all packages.
- **Verify:** Account deletion integration test + `NOTICE.txt` present in `PokoX` ZIP/APK/Web `/licenses`.

### `V1-18` — Durable Storage Adapters, Migrations & Backup Drill
- **Lane:** B (`server/`) | **Depends On:** `V1-07`, `V1-10`
- **Files:** `server/economy/`, `server/identity/`, `server/publishing/`, `server/moderation/`
- **Invariants:** Keep in-memory stores intact for fast CTest (`21-database-persistence-and-backups.md`); `SERIALIZABLE` ledger + unique `idem_key`; `SUM(delta) == 0` verified after restore drill.
- **Verify:** Migration up/down + restore conservation test passes on staging DB.

### `V1-19` — Server-Authoritative Anti-Cheat & Plausibility Clamping
- **Lane:** B (`server/host/`) | **Depends On:** `D22-03`, `V1-03`
- **Files:** `server/host/include/poko/host/host.hpp`, `server/tests/security/`
- **Invariants:** Enforce `kMaxSpeedPerTick` + arena bounds + slot isolation (`22-anti-cheat-and-server-authority-deep-dive.md`); rate-limit floods (`> 60 Hz`); preserve deterministic replay rings.
- **Verify:** `pokox_host_test` + `pokox_red_team_suite` verify teleport/speed/spoof rejection under ASan.

---

## Part 3 — Website & Web Portal (`WEB-01`–`WEB-06`)

### `WEB-01` — Public Landing, Download Mirror & SHA-256 Checksums
- **Lane:** Web + Coordinator | **Depends On:** `V1-08`
- **Files:** `web/`, `server/publishing/` (`client_latest`, `installer_mirror`)
- **Invariants:** Serve downloads strictly over HTTPS with published SHA-256 checksums (`16-website-and-web-portal.md`); zero unverified mirrors.
- **Verify:** Clean browser download of Windows ZIP & Android APK matches published SHA-256.

### `WEB-02` — Live Server Status & Capacity Page (`/status`)
- **Lane:** Web + B | **Depends On:** `V1-07`
- **Files:** `web/`, `server/ops/` (`capacity_page`)
- **Invariants:** Read-only cached status endpoint; rate-limited; never leaks internal host IPs/secrets.
- **Verify:** `pokox_ops_capacity_page_test` + live `/status` renders regional CCU.

### `WEB-03` — Web Auth (Firebase JWT + `HttpOnly` Sessions + CSRF)
- **Lane:** Web + B | **Depends On:** `V1-07`
- **Files:** `web/`, `server/identity/`
- **Invariants:** `HttpOnly; Secure; SameSite=Lax` cookies, CSRF tokens on all mutations, strict CSP & HSTS headers (`15-security-threat-model-and-tests.md`).
- **Verify:** Auth-boundary & CSRF negative tests pass.

### `WEB-04` — Creator Dashboard (API Keys, Submissions, Revenue)
- **Lane:** Web + B | **Depends On:** `WEB-03`, `V1-08`, `V1-10`
- **Files:** `web/`, `server/publishing/developer_api_keys`, `studio/shared/revenue/`
- **Invariants:** Requires `Device` trust (`G5`); scoped API keys hashed at rest; zero secret echo after creation.
- **Verify:** `pokox_publishing_developer_api_keys_test` + `pokox_studio_revenue_dashboard_test` + Playwright E2E.

### `WEB-05` — Moderator Console (`/app/mod` — Replay Clips & 2-Mod Audit)
- **Lane:** Web + B | **Depends On:** `WEB-03`, `V1-11`
- **Files:** `web/`, `server/moderation/`
- **Invariants:** Requires `Step-Up` moderator role; single moderator cannot finalize takedown (`G13`).
- **Verify:** E2E 2-moderator approval flow passes; single-mod attempt rejected.

### `WEB-06` — Automated Web Security Scan (OWASP / CSP / Auth Boundaries)
- **Lane:** Coordinator | **Depends On:** `WEB-01`–`WEB-05`
- **Files:** `tools/verify/`
- **Invariants:** Zero high/critical OWASP findings; CSP, HSTS, `nosniff`, and rate limits verified on staging.
- **Verify:** Security scan report saved in `artifacts/web-security-scan.md`.

---

## Part 4 — Version 2.0 Expansion (`V2-01`–`V2-08`)

### `V2-01` — Multi-Region Matchmaker & >20-CCU Instanced Sharding
- **Lane:** B | **Depends On:** `V1-14`
- **Invariants:** Preserve deterministic allocation tie-breaking; enforce per-region CCU limits.
- **Verify:** Multi-region allocation + cross-region latency tests pass.

### `V2-02` — Cross-Slot State Migration
- **Lane:** B + C | **Depends On:** `V2-01`
- **Invariants:** Atomic handoff of authority state + replay window without nonce reuse or item duplication.
- **Verify:** Live slot-drain migration soak passes with 0 state loss.

### `V2-03` — Order Book V2 (Full Limit Order Exchange)
- **Lane:** B | **Depends On:** `V1-10`, `V1-14`
- **Invariants:** Strict double-entry Pokoin/share conservation (`G10`) + anti-wash-trading checks.
- **Verify:** 1M-order matching + adversarial burst conservation tests pass.

### `V2-04` — Next-Gen GPU Renderer (Path Tracing, GI, Neural Upscaling)
- **Lane:** C | **Depends On:** `V1-14`
- **Invariants:** Feature-gated behind capability tiers (`G15`) with clean A-tier fallback.
- **Verify:** Visual golden comparisons + fallback tests pass on GPU & software Vulkan.

### `V2-05` — VR / XR Stereo Render & 6-DoF Input
- **Lane:** C + A | **Depends On:** `V2-04`
- **Invariants:** Fixed-timestep simulation decoupled from stereo frame rate.
- **Verify:** VR stereo pass + spatial UI interaction tests pass.

### `V2-06` — Full SVG / HTML UI Import in Studio
- **Lane:** C | **Depends On:** `V1-04`, `V1-14`
- **Invariants:** Strict parser bounds & sanitization (zero script execution from imported HTML/SVG).
- **Verify:** Malformed SVG/HTML fuzzing under ASan + round-trip UI tests pass.

### `V2-07` — Third-Party Identity Providers (Steam, Discord, Apple, Google)
- **Lane:** B + Web | **Depends On:** `V1-07`, `WEB-03`
- **Invariants:** Provider tokens verified server-side; linked accounts preserve `Step-Up` & revocation (`revocation_gate_test`).
- **Verify:** Provider link/unlink/revocation integration tests pass.

### `V2-08` — Creator Marketplace & 15+ Locale Expansion
- **Lane:** Web + B + C | **Depends On:** `V2-03`, `V1-12`
- **Invariants:** Signed asset bundles, automated revenue splits, RTL & font fallback verified across all locales.
- **Verify:** Marketplace purchase/download + pseudo-l10n CI checks pass.

### `V2-09` — Mute V2 (`let`/Loops/Structs) & Creator SDK Hot-Reload
- **Lane:** C (`mute/`, `studio/`) | **Depends On:** `V1-04`, `V1-14`
- **Invariants:** Preserve V1 `.mute` golden parity (`23-creator-sdk-and-mute-v2.md`); zero heap allocation in VM; `< 200 ms` Studio hot-reload.
- **Verify:** `mute_*_golden` + new Mute V2 struct/loop tests under ASan & `/W4 /WX` pass.

### `V2-10` — Live Windows ↔ Android Cross-Play Multiplayer
- **Lane:** A + D + B | **Depends On:** `V1-03`, `V1-06`, `V1-14`
- **Invariants:** Windows x64 and Android arm64 clients join the same `pokox_host` session with identical tick hashes (`G2`).
- **Verify:** Cross-device soak (`Windows` + `aykbwsgikzheyp7x`) passes with 0 desyncs.

### `V2-11` — Creator Payouts & AI-Assisted Moderation Triage
- **Lane:** E (`backend/`) + Web | **Depends On:** `V1-10`, `V1-11`, `V2-08`
- **Invariants:** Payouts require `Step-Up` KYC + conserved ledger (`G10`); AI triage only queues/prioritizes for 2-moderator approval (`G13`).
- **Verify:** Payout ledger conservation + moderation triage audit tests pass.

---

## Part 5 — LiveOps, AI Discovery & Disaster Recovery (`OPS-01`–`OPS-03`)

### `OPS-01` — Sandboxed `PokoBot` Support & Qdrant Semantic Discovery
- **Lane:** E (`backend/`) + Web | **Depends On:** `WEB-02`, `BE-04`
- **Files:** `server/ops/`, `backend/storage/qdrant/`, `web/`
- **Invariants:** `PokoBot` has zero access to JWTs, ledger, or moderation overrides (`29-ai-features-poko-bot-and-discovery.md`); Qdrant excludes `taken_down` games (`resolve_live()`).
- **Verify:** `pokox_ops_poko_bot_test` + prompt-injection negative tests + Qdrant discovery filter tests pass.

### `OPS-02` — Seasonal Events, Cross-Game Achievements & Zero-PII Analytics
- **Lane:** E (`backend/`) + B (`server/ops/`, `server/identity/`) | **Depends On:** `BE-01`, `V1-02`
- **Files:** `server/ops/`, `server/identity/`, `backend/workers/telemetry/`
- **Invariants:** Event schedules use signed server UTC only; zero PII/IPs in analytics (`30-liveops-events-seasons-and-analytics.md`).
- **Verify:** `pokox_ops_seasonal_events_test`, `pokox_ops_news_test`, `pokox_identity_cross_game_achievements_test`, `test_telemetry_gate.py`.

### `OPS-03` — DR Game-Day Drills & 1,000+ CCU Scale Verification
- **Lane:** E (`backend/tests/chaos/`, `backend/tests/load/`) | **Depends On:** `BE-06`
- **Files:** `backend/tests/chaos/`, `backend/tests/load/`, `backend/infra/`
- **Invariants:** `RPO <= 5 min`, `RTO <= 15 min` on DB failover; `1,200 CCU` autoscale keeps `SUM(delta) == 0` (`31-disaster-recovery-and-scale-testing.md`).
- **Verify:** Staging DB failover, region-outage, and `10x` traffic-spike drills pass.
