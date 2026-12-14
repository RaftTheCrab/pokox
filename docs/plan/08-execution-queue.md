# 08 — Active Execution Queue (AI-Executable Specification)

This queue replaces `old/02-work-queue.md` for all forward work starting **2026-12-11**.  
Every AI agent picking up a row **must** follow [`13-v1-agent-protocol-and-boundaries.md`](13-v1-agent-protocol-and-boundaries.md).

## Rules

1. **One atomic row = one behavior change, one PR, one test, one focused session.**
2. **Main builds and all tests pass at every commit** (Core CTest, SDL+Shell CTest, `/W4 /WX`, `clippy`, ASan where applicable).
3. **A row touches at most two modules** within its assigned Lane (`A`–`F`, `Coordinator`).
4. **Do not split an atomic row** until attempted and proven not to fit a session.
5. **A `GATE` failure stops the wave.** Do not start the next wave to "make progress elsewhere."

## Canonical ID Map

| Prefix | Scope | Spec Reference |
|---|---|---|
| `D22-*` | Dec 22 Playable Demo (Windows client + 4P host + `poko_shell` demo UI + ZIP) | `01`–`03` |
| `V1-*` | V1.0 Stable (Unified `pokox.exe`, Slices A/B, Studio, Android, VPS, Security, CI, RC) | `04`–`15`, `18`–`22` |
| `BE-*` | Backend Control Plane, Storage & Infra (`Postgres`, `Valkey`, `R2`, `D1`, Workers, Jobs, IaC) | `24`–`26` |
| `SEC-*` | Anti-DDoS, Edge Defense & 7-Domain Pentest / Fuzzing (`PENT-01`–`07`) | `15`, `27`–`28` |
| `WEB-*` | Website & Web Portal (Landing, `/status`, Auth, Creator/Mod Consoles, OWASP) | `16` |
| `OPS-*` | LiveOps, Sandboxed `PokoBot` / Qdrant Discovery, DR & 1,000+ CCU Scale | `29`–`31` |
| `V2-*` | Version 2.0 Expansion (Multi-Region, Order Book V2, Path Tracing, VR, Mute V2, Cross-Play) | `17`, `23` |

## Gate Register (`G1`–`G18`)

A failed gate stops the wave immediately; never waive a gate to make progress elsewhere. (`G14` and `G15` passed initial baseline checks on 2026-12-02; `V1-14` requires fresh post-edit evidence for all 18 gates in `artifacts/`.)

| Gate | Requirement | Wave | Consequence on Failure |
|---|---|---|---|
| `G1` | `10,000`-tick log produces byte-identical traces on Windows x64 & Android arm64 | `M1` | Stop all development until fixed |
| `G2` | Sim physics deterministic across Windows x64 & physical Android arm64 | `M1` | No Slice B or cross-play until fixed |
| `G3` | Crafted invalid state always rejected by `.pkB` / authority | `Baseline` | No network layer above it |
| `G4` | Replayed packet always dropped | `Baseline` | No game plane |
| `G5` | New device cannot reach `Device` trust without step-up | `WEB-04` | No economy or creator API keys |
| `G6` | Renaming Mute `@state` breaks UI build | `M1` | No shipped game UIs |
| `G7` | KTX2 transcodes cleanly on Vulkan and GL/ES | `M1` | No texture pipeline |
| `G8` | Chunk verification and `1,000`-point resume reliable | `M3` | No live client patcher |
| `G9` | Offline play grants `0` Pokoins | `M1`/`M3` | No offline mode |
| `G10` | Ledger conservation (`SUM(delta) == 0`) under `1M` transactions | `M3` | No market or payouts |
| `G11` | Platform CCU counter cannot race past `20` | `M1`/`BE` | No matchmaker |
| `G12` | `PUB-03` publish gates & Ed25519 signing cannot be bypassed | `M3` | No releases |
| `G13` | Audit log immutable; single moderator cannot act alone | `M3` | No moderation |
| `G14` | Share and Pokoin ledgers atomic under `100` traders | `M3` | No Exchange |
| `G15` | AA/AAA GPU features fall back cleanly to A tier | `V2` | No feature flags shipped |
| `G16` | Slice A holds `>= 30 fps` (`p95 <= 33.3 ms`, `0` ANRs) on Android 11+ | `M2` | No Android release |
| `G17` | Slice B holds `20` CCU and recovers `5%` packet loss via XOR-FEC | `M1` | No launch |
| `G18` | All 7 `PENT-01`–`07` domains pass under ASan, fuzzing & live host | `M4` | No production launch |

---

## Wave-Ordered Atomic Execution Queue

Every row below is one atomic PR/session. Follow [`13-v1-agent-protocol-and-boundaries.md`](13-v1-agent-protocol-and-boundaries.md) for lane ownership and verification. Detailed file paths, invariants, and exact commands for each parent ID live in Parts 1–5 below.

### Wave 0 — December 22 Playable Demo (`D22-01`–`D22-08`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `D22-01a` | Add `PlayerInput`, `set_player_input()`, `set_scripted_mode()` to `DemoLoop` | A | — | `pokox_demo_loop_test` + `pokox_client_demo_determinism` byte-identical |
| `D22-01b` | Wire WASD, right-drag camera orbit, and scroll zoom in `demo_window.cpp` | A | `D22-01a` | `pokox_demo_window.exe --frames 5 --capture artifacts/d22-01.png` passes |
| `D22-02a` | Decode `Poko.pmes` via `decode_pokomesh()` with per-slot tint & `yaw` | A | `D22-01b` | `pokox_demo_window.exe --frames 5 --capture artifacts/d22-02.png` renders Poko |
| `D22-02b` | Install `assets/characters/Poko.pmes` in `CMakeLists.txt` CPack rules | Coordinator | `D22-02a` | `cpack` clean-folder extract includes `assets/characters/Poko.pmes` |
| `D22-03a` | Expand `kDemoSchemaText` (`p1..p4` x/z/yaw + `score`) preserving IDs `1` & `2` | B | — | `pokox_host_test` passes (`/W4 /WX` + ASan) |
| `D22-03b` | Enforce slot-to-client ownership in `HostServer` | B | `D22-03a` | `pokox_host_test` + `run-soak-0f34ae74.ps1` (`0` errors) |
| `D22-04a` | Add non-blocking `SessionClient` state machine (`poll(0)`) in `demo_window.cpp` | A | `D22-01b`, `D22-03b` | Connects to `pokox_host.exe` without blocking render thread |
| `D22-04b` | Throttle `send_input()` to `30 Hz` and render remote `p1..p4` slots | A | `D22-04a`, `D22-02a` | Two `pokox_demo_window.exe` clients move independently and score |
| `D22-04c` | Wire F-08 `SessionClient::reconnect(session_id, nonce)` on socket drop | A | `D22-04b` | Socket drop auto-recovers seat and score without state loss |
| `D22-05a` | Bump `POKO_SHELL_ABI_VERSION` to `7`; add `POKO_UI_MODE_DEMO` | A | — | `cargo clippy -- -D warnings` + `ctest -R "shell_\|c_abi"` pass |
| `D22-05b` | Implement 3 Demo Mode screens (`Connect`, `HUD`, `Pause/Reconnect`) | A | `D22-05a` | `SHL-02`–`SHL-14` unchanged; Demo Mode renders `Classic` widgets |
| `D22-06a` | Forward SDL3 events via `sdl_event_bridge`; pass non-HUD drags to camera | A | `D22-04b`, `D22-05b` | UI clicks and 3D camera orbit work without input conflict |
| `D22-06b` | Composite `PokoTextureUpdate` deltas & `poko_shell_mesh` via `SDL_RenderGeometry` | A | `D22-06a` | **Connect**, **Play Online**, **Solo Practice**, **Pause**, **Quit** work |
| `D22-07` | Add `Play.bat`, `Host-Local.bat`, and clean-folder ZIP packaging | Coordinator | `D22-06b` | Clean extract in `artifacts/clean-package-run/` runs `Play.bat` |
| `D22-08` | Run live 2-machine / VPS 5+ min playtest with 1 reconnect cycle | Coordinator | `D22-07` | Playtest log saved in `artifacts/dec22-playtest.md` |
| **GATE** | **GATE D22 — Dec 22 Playable Demo** | Coordinator | `D22-08` | `240/240` core + `255/255` SDL/Shell + clean ZIP + 2-PC playtest |

### Wave 1 — V1.0 Unified Client, Games, Studio & Polish (`M1`: `V1-01`–`V1-04`, `V1-15`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `V1-01a` | Preserve `--version` / `--build-info` CLI paths in `engine/foundation/src/main.cpp` | C | `GATE D22` | `pokox_build_info` and `version_integration` pass |
| `V1-01b` | Wire unified Vulkan/SDL3 + `poko_shell` UI launch as default in `pokox.exe` | C + A | `V1-01a` | `shell_vulkan_ui_pass` + interactive `pokox.exe` launch pass |
| `V1-02a` | Wire Slice A (*Poko Bakery*) `.ui.json` screens + `bakery_click.mute` in `pokox.exe` | C | `V1-01b` | `pokox_bakery_screens_test` + interactive Bakery loop pass |
| `V1-02b` | Enforce offline `0`-Pokoin guard (`G9`) & idempotent online grant (`G10`) | B | `V1-02a` | `pokox_client_offline_mode_test` + `pokox_economy_ledger_conservation_test` |
| `V1-03a` | Implement fixed-point character controller for Slice B (*Poko Playground*) | C | `V1-01b` | `pokox_character_controller_test` passes (`G2` determinism) |
| `V1-03b` | Wire XOR-FEC packet recovery & strict `20`-CCU platform cap (`G11`, `G17`) | B | `V1-03a` | `pokox_net_xor_fec_test` + 20-client `5%` loss soak pass |
| `V1-04a` | Build `SceneEditor` visual viewport, inspector & `run_rule_preview()` UI | C | `V1-01b` | `pokox_studio_min_test` passes |
| `V1-04b` | Wire undo/redo and deterministic `.pkx`/`.pkb` export in visual Studio | C | `V1-04a` | Interactive create/preview/export smoke passes |
| `V1-15a` | Add presentation-only SDL3 audio mixer (`<= 16 MB`, max `8` voices/tick) | C | `V1-01b` | Audio unit tests pass + `pokox_client_demo_determinism` unchanged |
| `V1-15b` | Add `Poko.pmes` presentation animation & game-feel polish (zero `WorldHostContext` mutation) | C | `V1-15a` | Animation tests pass + `G2` tick hashes identical |
| **GATE** | **GATE M1 — `G1`, `G2`, `G6`, `G11`, `G17`** | Coordinator | `V1-02b`–`V1-15b` | Stop if any determinism, CCU cap, or loss-soak check fails |

### Wave 2 — V1.0 Android Gameplay & `G16` (`M2`: `V1-05`–`V1-06`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `V1-05a` | Decouple fixed-timestep sim from render thread in `poko_jni_bridge.cpp` | D | `V1-02b` | `pokox_android_jni_handle_test` + `pokox_android_lifecycle_test` pass |
| `V1-05b` | Wire Slice A touch controls & Compose `SurfaceView` chrome (`PokoActivity`) | D | `V1-05a` | `pokox_android_compose_surface_test` + `tools/android/smoke.py` pass |
| `V1-06` | Profile Release APK (`assembleRelease`) 60 s on physical Android 11+ (`G16`) | D | `V1-05b` | `tools/android/perf_g16.py` (`>= 30 fps`, `p95 <= 33.3 ms`, `0` ANRs) |
| **GATE** | **GATE M2 — `G16` Android 30 fps** | Coordinator | `V1-06` | Evidence logged in `artifacts/android-g16/` |

### Wave 3 — Backend Control Plane, Storage & Infra (`BE-01`–`BE-06`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `BE-01a` | Implement Postgres `0001`–`0006` migrations (`SERIALIZABLE` ledger, immutable audit) | E | `GATE D22` | `migrate.sh` idempotent; Postgres 18.6 integration tests pass |
| `BE-01b` | Implement Valkey, R2 content-addressed bundles & D1 word adapters | E | `BE-01a` | `backend/tests/integration/` passes against real Valkey + local R2 |
| `BE-02a` | Build `workers/edge` & `workers/ratelimit` (CSP/HSTS + Valkey `429` limits) | E | `BE-01b` | Rate-limit `429` & strict security header tests pass |
| `BE-02b` | Build `workers/auth` (Firebase JWT `aud`/`iss`/`exp` + Valkey revocation) | E | `BE-02a` | `pytest backend/workers/auth/tests` + forged-JWT refusal pass |
| `BE-03a` | Build `workers/match` (`kPlatformCcuCap=20` `G11`, `TicketSigner` + F-08 nonces) | E | `BE-02b` | `1,000 req/s` `allocate` load test passes without CCU race |
| `BE-03b` | Build `workers/control` (ignore slot-reported counts on `/dev/slot/heartbeat`) & `jobs/wake` | E | `BE-03a` | `cold_start` wake test (`< 10 s`) + spoofed-count ignore pass |
| `BE-04a` | Build `workers/economy` (`Idempotency-Key`, `SERIALIZABLE` ledger `G10`) | E | `BE-01b`, `BE-02b` | `test_economy_legal_gate.py` + Postgres conservation tests pass |
| `BE-04b` | Build `workers/publishing` (Ed25519 manifest signing `G12`, takedown) & `workers/moderation` (2-mod `G13`) | E | `BE-04a` | `test_takedown_gate.py` + `test_moderation_gate.py` pass |
| `BE-05a` | Implement `reconcile` (`sev0` on non-zero ledger diff) & `r_compute` cron jobs | E | `BE-01b`, `BE-04a` | `reconcile` detects injected diff and passes clean `SUM(delta)==0` run |
| `BE-05b` | Implement `replay_flush`, `gdpr_erasure` (PII anonymized, `SUM(delta)==0`), & `backups` jobs | E | `BE-05a` | `test_gdpr_erasure.py` + backup restore conservation drill pass |
| `BE-06a` | Build non-root Docker/K8s/Edgegap/Terraform IaC, `0600` secrets & `wss://` TLS | E | `BE-03b`, `BE-05b` | Staging Terraform apply succeeds with `0600` secret permissions |
| `BE-06b` | Wire `sev0`–`sev3` observability alerts & run `tests/load/` + `tests/chaos/` (`cold_start`, `failover`, `outage`) | E | `BE-06a` | Staging load & chaos drills pass with alerts firing accurately |
| **GATE** | **GATE BE — Backend Control Plane Ready** | Coordinator | `BE-06b` | All `BE-01`–`BE-06` integration, load, and chaos suites green |

### Wave 4 — Production Hosting, Economy, Moderation & Full UI (`M3`: `V1-07`–`V1-08`, `V1-10`–`V1-12`, `V1-16`–`V1-19`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `V1-07a` | Deploy Linux VPS `wss://` TLS proxy (`0600` secrets) + `pokox_host` `systemd` unit | B | `GATE D22`, `BE-02b` | Live `wss://` connect + reconnect passes |
| `V1-07b` | Enforce production Firebase JWT verification (reject unverified/forged tokens) | B | `V1-07a` | Forged-token refusal test passes |
| `V1-08a` | Wire client `1,000`-point chunk resume & Ed25519 signature check in patcher (`G8`) | A | `V1-07b` | `pokox_client_chunk_cache_test` + `pokox_client_patcher_test` pass |
| `V1-08b` | Enforce unbypassable `PUB-03` publish gate & delta patch registry (`G12`) | B | `V1-08a`, `BE-04b` | `pokox_publishing_publish_gate_test` + `pokox_publishing_delta_patch_test` pass |
| `V1-10a` | Wire live economy faucets/sinks with `idem_key` (`1M`-tx `G10` conservation) | B | `V1-02b`, `V1-07b` | `pokox_economy_ledger_conservation_test` + `pokox_economy_sim_test` pass |
| `V1-10b` | Build `exchange.rs` & `treasury.rs` UI (`100`-trader atomic exchange `G14`) | A | `V1-10a` | `pokox_economy_trade_trust_test` + `poko_shell` clippy pass |
| `V1-11a` | Implement `MOD-05` appeal queue & deterministic replay-clip attachment | B | `V1-07b`, `V1-08b` | `pokox_mod_replay_clips_test` passes |
| `V1-11b` | Enforce append-only audit log & 2-moderator quorum (`G13`) across `publishing`/`moderation` | B | `V1-11a` | `pokox_mod_game_trust_test` + `pokox_publish_release_registry_test` pass |
| `V1-12a` | Replace all placeholder tabs in `poko_shell` with real V1.0 data | A + C | `V1-01b`, `V1-04b` | Zero placeholder tabs; `cargo clippy -- -D warnings` passes |
| `V1-12b` | Wire `en`/`zh`/`ar` RTL L10n (`LOC-01`–`09`) & UIA/TalkBack accessibility | A + D | `V1-12a` | `pokox_ui_l10n_test`, `pokox_ui_rtl_test`, `pokox_ui_uia_test`, `pokox_ui_android_a11y_test` |
| `V1-16a` | Wire zero-PII crash reporting & structured JSON logs in `engine/foundation` + `pokox_host` | B + Coordinator | `V1-07b` | `pokox_crash_report_test` passes with zero PII/JWTs in logs |
| `V1-16b` | Wire staging tick-budget, CCU & conservation-diff alert thresholds | B + Coordinator | `V1-16a` | Staging log/alert drill triggers expected alerts |
| `V1-18a` | Implement durable DB storage adapters keeping in-memory CTest stores intact | B | `V1-07b`, `V1-10a` | `SERIALIZABLE` ledger + `idem_key` tests pass on staging DB |
| `V1-18b` | Run migration up/down & backup-restore conservation drill (`SUM(delta) == 0`) | B | `V1-18a` | Restore conservation test passes on staging DB |
| `V1-19a` | Enforce `kMaxSpeedPerTick`, arena bounds & slot isolation in `HostServer` | B | `D22-03b`, `V1-03b` | `pokox_host_test` rejects teleport/speed/spoof under ASan |
| `V1-19b` | Enforce `> 60 Hz` input flood rate-limiting preserving deterministic replay rings | B | `V1-19a` | `pokox_red_team_suite` flood & replay checks pass under ASan |
| **GATE** | **GATE M3 — `G8`, `G9`, `G10`, `G12`, `G13`, `G14`** | Coordinator | `V1-07`–`V1-19` | Stop if any auth, patcher, ledger conservation, or 2-mod audit check fails |

### Wave 5 — Website & Web Portal (`WEB-01`–`WEB-06` + `V1-17`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `WEB-01` | Build public landing, HTTPS download mirror & published SHA-256 checksums | F + Coordinator | `V1-08b` | Downloaded Windows ZIP & Android APK match published SHA-256 |
| `WEB-02` | Build read-only cached `/status` regional CCU & capacity page | F + B | `V1-07b` | `pokox_ops_capacity_page_test` + live `/status` renders without IP leaks |
| `WEB-03` | Wire Web Auth (Firebase JWT, `HttpOnly; Secure; SameSite=Lax`, CSRF, CSP/HSTS) | F + B | `V1-07b` | Auth-boundary & CSRF negative tests pass |
| `WEB-04a` | Build Creator API key management (`Device` trust `G5`, hashed at rest, zero secret echo) | F + B | `WEB-03`, `V1-08b` | `pokox_publishing_developer_api_keys_test` passes |
| `WEB-04b` | Build Creator submissions & revenue dashboard UI + Playwright E2E | F + B | `WEB-04a`, `V1-10a` | `pokox_studio_revenue_dashboard_test` + Playwright E2E pass |
| `WEB-05` | Build Moderator Console (`/app/mod` replay clips + 2-mod `Step-Up` approval `G13`) | F + B | `WEB-03`, `V1-11b` | E2E 2-mod approval passes; single-mod attempt rejected |
| `V1-17a` | Wire GDPR/account deletion anonymizing `user_id` while preserving `SUM(delta)==0` | B + F | `V1-08b`, `WEB-03` | Account deletion integration test passes |
| `V1-17b` | Ship `NOTICE.txt` in Windows ZIP, Android APK & Web `/licenses` | Coordinator + F | `V1-17a` | `NOTICE.txt` verified in all 3 distribution artifacts |
| `WEB-06` | Run automated OWASP / CSP / HSTS / auth-boundary web security scan | Coordinator | `WEB-01`–`WEB-05`, `V1-17b` | `0` high/critical findings; report in `artifacts/web-security-scan.md` |
| **GATE** | **GATE WEB — Web Portal & Compliance Ready** | Coordinator | `WEB-06` | All web E2E, `NOTICE.txt`, and OWASP checks green |

### Wave 6 — Security Hardening, CI Matrix & V1.0 RC Sign-Off (`M4`: `SEC-01`–`SEC-02`, `V1-09`, `V1-13`, `V1-14`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `SEC-01a` | Enforce `5 s` WS handshake deadline, `kMaxPeersPerIp` & zero-amp pre-auth drops | B | `V1-07b` | `500`-socket Slowloris + `10,000 pkt/s` garbage flood pass under ASan |
| `SEC-01b` | Verify queue dedup & `50 req/s` `429` Valkey rate-limit flood handling | E + B | `BE-02a`, `SEC-01a` | Rate-limit flood test passes with flat RSS |
| `SEC-02a` | Run `10,000+` ASan/UBSan fuzz iterations on Mute VM & `.pkx`/`.pmes`/`.ktx2` parsers | B + C | `V1-08b` | `0` sanitizer crashes or UB in parser/VM fuzzing |
| `SEC-02b` | Verify economy races, supply chain & SSRF/secrets domains (`PENT-04`, `06`, `07`) | B + F | `WEB-06`, `SEC-02a` | Report saved in `artifacts/pentest-v1/` |
| `V1-09` | Execute formal `PENT-01`–`07` red-team pass under ASan & live host (`G18`) | B | `SEC-01b`, `SEC-02b` | `pokox_red_team_suite` + extended PENT harness pass with `0` failures |
| `V1-13` | Enable full GitHub Actions CI matrix (Windows `/W4 /WX`, Linux ASan, Android Release) | Coordinator | `GATE M2`, `V1-09` | Green CI run on PR and release tag |
| `V1-14` | Collect fresh post-edit evidence for `G1`–`G18` & sign off V1.0 Release Candidate | Coordinator | `V1-13`, `GATE BE`, `GATE M3`, `GATE WEB` | Clean-folder Windows ZIP, Android APK, and Linux VPS artifacts signed off |
| **GATE** | **GATE M4 — V1.0 Release Candidate (`G1`–`G18`)** | Coordinator | `V1-14` | All 18 gates verified in `artifacts/` per `14-v1-release-and-ops-runbook.md` |

### Wave 7 — LiveOps, AI Discovery & Disaster Recovery (`OPS-01`–`OPS-03`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `OPS-01a` | Deploy sandboxed `PokoBot` (zero JWT/ledger/mod access) with prompt-injection tests | E + F | `WEB-02`, `BE-04b` | `pokox_ops_poko_bot_test` + negative injection tests pass |
| `OPS-01b` | Wire Qdrant semantic discovery excluding `taken_down` games (`resolve_live()`) | E + F | `OPS-01a` | Qdrant discovery filter tests pass |
| `OPS-02a` | Ship signed-UTC seasonal events & cross-game achievements | E + B | `BE-01b`, `V1-02b` | `pokox_ops_seasonal_events_test`, `pokox_ops_news_test`, `pokox_identity_cross_game_achievements_test` |
| `OPS-02b` | Wire zero-PII telemetry pipeline (`workers/telemetry`) | E | `OPS-02a` | `test_telemetry_gate.py` passes with zero PII/IPs |
| `OPS-03a` | Execute staging DB failover & region-outage drills (`RPO <= 5 m`, `RTO <= 15 m`) | E | `BE-06b` | Failover & region-outage drills pass within RPO/RTO |
| `OPS-03b` | Execute `10x` traffic-spike (`1,200 CCU`) autoscale drill | E | `OPS-03a` | Autoscale drill passes keeping `SUM(delta) == 0` |
| **GATE** | **GATE OPS — Production Scale & DR Verified** | Coordinator | `OPS-03b` | DR & scale drills logged with zero conservation drift |

### Wave 8 — Version 2.0 Expansion (`V2-01`–`V2-11`)

| ID | Task | Lane | Depends on | Done when |
|---|---|---|---|---|
| `V2-01` | Multi-region matchmaker & `>20`-CCU instanced sharding | B | `GATE M4` | Multi-region allocation & cross-region latency tests pass |
| `V2-02` | Cross-slot atomic state & replay-window migration | B + C | `V2-01` | Live slot-drain migration soak passes with `0` state loss |
| `V2-03` | Order Book V2 (full limit order exchange + anti-wash-trading) | B | `V1-10a`, `GATE M4` | `1M`-order matching + adversarial burst conservation tests pass |
| `V2-04` | Next-Gen GPU Renderer (path tracing, GI, neural upscaling behind `G15` tiers) | C | `GATE M4` | Visual goldens + A-tier fallback pass on GPU & software Vulkan |
| `V2-05` | VR / XR stereo render & 6-DoF input decoupled from fixed-timestep sim | C + A | `V2-04` | VR stereo pass + spatial UI interaction tests pass |
| `V2-06` | Full sanitized SVG / HTML UI import in Studio (zero script execution) | C | `V1-04b`, `GATE M4` | Malformed SVG/HTML fuzzing under ASan + round-trip UI tests pass |
| `V2-07` | Third-party identity providers (Steam, Discord, Apple, Google) + revocation | B + F | `V1-07b`, `WEB-03` | Provider link/unlink/`revocation_gate_test` pass |
| `V2-08a` | Build Creator Marketplace (signed asset bundles & automated revenue splits) | F + B | `V2-03`, `GATE M4` | Marketplace purchase/download tests pass |
| `V2-08b` | Expand client & Studio localization to 15+ locales with RTL & font fallback | C + F | `V1-12b`, `V2-08a` | Pseudo-l10n CI & font-fallback checks pass across all locales |
| `V2-09a` | Implement Mute V2 (`let`/loops/structs, zero VM heap alloc) preserving V1 parity | C | `GATE M4` | `mute_*_golden` + Mute V2 struct/loop tests under ASan & `/W4 /WX` pass |
| `V2-09b` | Wire `< 200 ms` Studio hot-reload & creator starter templates | C | `V1-04b`, `V2-09a` | Studio hot-reload benchmark (`< 200 ms`) & template tests pass |
| `V2-10` | Live Windows ↔ Android cross-play multiplayer (`G2` identical tick hashes) | A + D + B | `V1-03b`, `V1-06`, `GATE M4` | Cross-device soak (`Windows` + `aykbwsgikzheyp7x`) passes with `0` desyncs |
| `V2-11a` | Wire creator payouts (`Step-Up` KYC, conserved ledger `G10`) | E + F | `V1-10a`, `V2-08a` | Payout ledger conservation tests pass |
| `V2-11b` | Wire AI-assisted moderation triage (queues/prioritizes for 2-mod approval `G13`) | E + F | `V1-11b`, `V2-11a` | Moderation triage audit tests pass |
| **GATE** | **GATE V2 — Version 2.0 Feature Complete** | Coordinator | `V2-01`–`V2-11b` | All V2.0 cross-play, conservation, and tier-fallback tests green |

---

## Part 1 — December 22 Playable Demo (`D22-01`–`D22-08`)

### `D22-01` — WASD + Camera-Relative Player Movement
- **Lane:** A (`client/windows/bridge/`) | **Depends On:** —
- **Files:** `client/windows/bridge/include/poko/shell/demo_loop.hpp`, `src/demo_loop.cpp`, `tools/demo_window.cpp`
- **Invariants:** Preserve deterministic `scripted_mode = true` default when `set_player_input()` is not used (`pokox_client_demo_determinism` and `pokox_demo_loop_test` must remain byte-identical). Clamp arena coordinates to `[-8.0, +8.0]` m; normalize diagonal input.
- **Verify:** `ctest --test-dir build-win-sdl-shl -C Debug -R "pokox_client_demo_determinism|pokox_demo_loop_test"` + `pokox_demo_window.exe --frames 5 --capture artifacts/d22-01.png`.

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

## Part 2 — Final Stable Version 1.0 (`V1-01`–`V1-19`)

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

### `V1-15` — Presentation Audio, Character Animation & Game Feel
- **Lane:** C (`engine/audio/`, `engine/animation/`) | **Depends On:** `V1-01`
- **Files:** `engine/audio/`, `engine/animation/`, `client/windows/bridge/`
- **Invariants:** Presentation-only (`18-audio-animation-and-polish.md`); zero mutation of `WorldHostContext` or tick hashes (`G2`). Audio buffer caps `<= 16 MB`, max `8` concurrent voices/tick.
- **Verify:** Audio/animation unit tests pass + `pokox_client_demo_determinism` remains unchanged.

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

---

## Part 2C — Security, Anti-DDoS & Pentest (`SEC-01`–`SEC-02`)

### `SEC-01` — Anti-DDoS, Slowloris, Pre-Auth Drop & Rate-Limit Suite
- **Lane:** B + E (`server/host/`, `backend/workers/ratelimit/`) | **Depends On:** `BE-02`
- **Files:** `server/host/include/poko/host/ws_host.hpp`, `host.hpp`, `backend/workers/ratelimit/`, `backend/tests/load/`
- **Invariants:** `5 s` WS handshake deadline, `kMaxPeersPerIp`, zero-amplification pre-auth drops, queue dedup, and `429` Valkey rate limits (`27-anti-ddos-and-edge-defense.md`).
- **Verify:** `500`-socket Slowloris + `10,000 pkt/s` garbage flood + `50 req/s` rate-limit tests pass under ASan with flat RSS.

### `SEC-02` — 7-Domain Pentest & Parser Fuzzing Harness (`PENT-01`–`07`)
- **Lane:** B + C + F (`server/tests/security/`, `tools/verify/`) | **Depends On:** `V1-08`, `WEB-06`
- **Files:** `server/tests/security/`, `mute/tests/`, `engine/resource/tests/`, `tools/verify/`
- **Invariants:** Cover all 7 domains in `28-pentest-playbook-and-anti-hack.md` (network/framing, auth/tickets, Mute VM + `.pkx`/`.pmes`/`.ktx2` fuzzing, economy races, OWASP web, supply chain, SSRF/secrets).
- **Verify:** `10,000+` fuzz iterations under ASan/UBSan + OWASP scan + `pokox_red_team_suite` pass; report saved in `artifacts/pentest-v1/`.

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

## Part 4 — Version 2.0 Expansion (`V2-01`–`V2-11`)

### `V2-01` — Multi-Region Matchmaker & >20-CCU Instanced Sharding
- **Lane:** B | **Depends On:** `V1-14`
- **Files:** `server/matchmaker/`, `backend/workers/match/`
- **Invariants:** Preserve deterministic allocation tie-breaking; enforce per-region CCU limits.
- **Verify:** Multi-region allocation + cross-region latency tests pass.

### `V2-02` — Cross-Slot State Migration
- **Lane:** B + C | **Depends On:** `V2-01`
- **Files:** `server/host/`, `server/matchmaker/`, `engine/scene/`
- **Invariants:** Atomic handoff of authority state + replay window without nonce reuse or item duplication.
- **Verify:** Live slot-drain migration soak passes with 0 state loss.

### `V2-03` — Order Book V2 (Full Limit Order Exchange)
- **Lane:** B | **Depends On:** `V1-10`, `V1-14`
- **Files:** `server/economy/`, `backend/workers/economy/`
- **Invariants:** Strict double-entry Pokoin/share conservation (`G10`) + anti-wash-trading checks.
- **Verify:** 1M-order matching + adversarial burst conservation tests pass.

### `V2-04` — Next-Gen GPU Renderer (Path Tracing, GI, Neural Upscaling)
- **Lane:** C | **Depends On:** `V1-14`
- **Files:** `engine/render/`, `engine/rhi/`
- **Invariants:** Feature-gated behind capability tiers (`G15`) with clean A-tier fallback.
- **Verify:** Visual golden comparisons + fallback tests pass on GPU & software Vulkan.

### `V2-05` — VR / XR Stereo Render & 6-DoF Input
- **Lane:** C + A | **Depends On:** `V2-04`
- **Files:** `engine/render/`, `engine/platform/`, `client/windows/bridge/`
- **Invariants:** Fixed-timestep simulation decoupled from stereo frame rate.
- **Verify:** VR stereo pass + spatial UI interaction tests pass.

### `V2-06` — Full SVG / HTML UI Import in Studio
- **Lane:** C | **Depends On:** `V1-04`, `V1-14`
- **Files:** `studio/shared/ui_document/`, `studio/windows/`
- **Invariants:** Strict parser bounds & sanitization (zero script execution from imported HTML/SVG).
- **Verify:** Malformed SVG/HTML fuzzing under ASan + round-trip UI tests pass.

### `V2-07` — Third-Party Identity Providers (Steam, Discord, Apple, Google)
- **Lane:** B + F | **Depends On:** `V1-07`, `WEB-03`
- **Files:** `server/identity/`, `backend/workers/auth/`, `web/`
- **Invariants:** Provider tokens verified server-side; linked accounts preserve `Step-Up` & revocation (`revocation_gate_test`).
- **Verify:** Provider link/unlink/revocation integration tests pass.

### `V2-08` — Creator Marketplace & 15+ Locale Expansion
- **Lane:** F + B + C | **Depends On:** `V2-03`, `V1-12`
- **Files:** `web/`, `server/publishing/`, `assets/strings/`, `studio/`
- **Invariants:** Signed asset bundles, automated revenue splits, RTL & font fallback verified across all locales.
- **Verify:** Marketplace purchase/download + pseudo-l10n CI checks pass.

### `V2-09` — Mute V2 (`let`/Loops/Structs) & Creator SDK Hot-Reload
- **Lane:** C (`mute/`, `studio/`) | **Depends On:** `V1-04`, `V1-14`
- **Files:** `mute/`, `studio/windows/scene_editor/`
- **Invariants:** Preserve V1 `.mute` golden parity (`23-creator-sdk-and-mute-v2.md`); zero heap allocation in VM; `< 200 ms` Studio hot-reload.
- **Verify:** `mute_*_golden` + new Mute V2 struct/loop tests under ASan & `/W4 /WX` pass.

### `V2-10` — Live Windows ↔ Android Cross-Play Multiplayer
- **Lane:** A + D + B | **Depends On:** `V1-03`, `V1-06`, `V1-14`
- **Files:** `client/windows/`, `client/android/`, `server/host/`
- **Invariants:** Windows x64 and Android arm64 clients join the same `pokox_host` session with identical tick hashes (`G2`).
- **Verify:** Cross-device soak (`Windows` + `aykbwsgikzheyp7x`) passes with 0 desyncs.

### `V2-11` — Creator Payouts & AI-Assisted Moderation Triage
- **Lane:** E (`backend/`) + F | **Depends On:** `V1-10`, `V1-11`, `V2-08`
- **Files:** `backend/workers/economy/`, `backend/workers/moderation/`, `web/`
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

---

## Checkpoint Deliverables (Playable vs Developer-Facing)

| Checkpoint | Playable (User-Facing) | Developer / Ops-Facing |
|---|---|---|
| **After `GATE D22`** | Friends unzip `PokoX-Demo.zip`, double-click `Play.bat`, enter a name, and play 4P WASD `Poko.pmes` arena multiplayer with auto-reconnect | `pokox_host.exe` 4-slot authority + `HostRuleRunner`, `poko_shell` ABI v7 Demo Mode, clean-folder CPack ZIP |
| **After `GATE M1`** | Unified `pokox.exe` launches Slice A (*Poko Bakery*) offline/online and Slice B (*Poko Playground*) 20-CCU physics with audio & animation | Visual Studio editor (`SceneEditor` + `.pkx`/`.pkb` export), `G1`/`G2` cross-arch determinism, XOR-FEC loss recovery (`G17`) |
| **After `GATE M2`** | Physical Android 11+ Release APK plays Slice A smoothly at `>= 30 fps` with touch controls | `poko_jni_bridge` decoupled sim/render + Compose `SurfaceView` + `perf_g16.py` device evidence |
| **After `GATE BE`** | — | Stateless `backend/` workers (`edge`, `auth`, `match`, `economy`, `publishing`, `moderation`), Postgres `0001`–`0006`, Valkey/R2/D1, cron jobs, Terraform IaC |
| **After `GATE M3`** | Full V1.0 client (`en`/`zh`/`ar` RTL, zero placeholder tabs), `wss://` production servers, chunked auto-updater, live Pokoin economy & Exchange | `PUB-03` unbypassable signing (`G12`), 2-mod audit (`G13`), durable DB adapters, zero-PII crash/alerts, server anti-cheat |
| **After `GATE WEB`** | Public website, verified SHA-256 downloads, `/status` capacity, Creator Dashboard, Moderator Console, `/licenses` | `HttpOnly`/CSRF auth, `Device`-trust API keys, GDPR deletion preserving `SUM(delta)==0`, clean OWASP scan |
| **After `GATE M4`** | **PokoX V1.0 Launch** (Windows ZIP, Android APK/AAB, Linux VPS) | Full GitHub Actions CI matrix, `10k+` ASan fuzzing, `PENT-01`–`07` (`G18`), fresh `G1`–`G18` artifact sign-off |
| **After `GATE OPS`** | Seasonal events, cross-game achievements, sandboxed `PokoBot` help, semantic game discovery | Zero-PII telemetry, Qdrant `resolve_live()` filtering, verified `RPO <= 5 m` / `RTO <= 15 m` & `1,200 CCU` autoscale |
| **After `GATE V2`** | **PokoX V2.0** (Windows ↔ Android cross-play, Creator Marketplace, 15+ locales, VR/path-tracing tiers, Order Book V2) | Multi-region sharding, cross-slot migration, Mute V2 (`< 200 ms` hot-reload), sanitized SVG/HTML import, creator payouts |

---

## Pre-Mortem & Behavioral Guardrails

| Risk | Impact | Warning Sign | Structural Prevention |
|---|---|---|---|
| **Scope collapse before Dec 22** | Misses playable demo | Adding V1.0 tabs/systems into `demo_window` or `POKO_UI_MODE_DEMO` | Strict cut list in `01-dec22-demo-overview.md`; Demo Mode hides all non-demo tabs |
| **Determinism drift on arm64** | Breaks `G1`/`G2` & cross-play | Enabling `/fp:fast` or mutating `WorldHostContext` from audio/anim | `poko_fp_strict_flags` + `G1`/`G2` stop-the-line gate + compile-time separation |
| **Bypassing `GATE`s to "make progress"** | Broken foundation compounds | Starting Wave `N+1` while Wave `N` gate is red | Rule 5: a `GATE` failure stops the wave; Coordinator enforces post-edit evidence |
| **Ledger or CCU race under load** | Infinite Pokoins or >20-CCU overload | Non-serializable writes, missing `idem_key`, trusting client/slot counts | `SERIALIZABLE` Postgres ledger, unique `idem_key`, `kPlatformCcuCap=20`, `/dev/slot/heartbeat` ignores slot counts |
| **Placeholder UI shipping in V1.0** | Feels unfinished / broken | Disabled buttons or mock data in `poko_shell` or `web/` | `V1-12a` + `M1`/`M3` quality bar: zero placeholder tabs in `POKO_UI_MODE_FULL` |
