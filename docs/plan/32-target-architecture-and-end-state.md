# 32 — Target Architecture & End-State Blueprint

This document defines **how everything in Project Poko fits together at V1.0 and V2.0**—clients, engine, Studio/Mute, authoritative game hosts, stateless backend control plane, storage, web portal, and trust boundaries. Every component below maps directly to specs `01`–`31` and [`08-execution-queue.md`](08-execution-queue.md).

---

## 1. System Topology (End-State)

```text
+------------------------------------------------------------------------------+
|                            PLAYER & CREATOR CLIENTS                          |
|                                                                              |
|  Windows (pokox.exe)                        Android (PokoActivity APK/AAB)   |
|  - SDL3 + Vulkan 1.3 (D3D12/GL fallback)    - Compose Chrome + SurfaceView   |
|  - poko_shell (Rust egui, en/zh/ar RTL)     - poko_jni_bridge (GLES3/Vulkan) |
|  - Studio (SceneEditor + .pkx/.pkb export)  - Touch + TalkBack a11y          |
|  - Chunked Patcher (1,000-pt resume, Ed25519)                                |
+---------------------------+------------------------------+-------------------+
                            | HTTPS (REST / JSON)          | WSS (RFC 6455,
                            v                              | HMAC + XOR-FEC)
+---------------------------------------------------+      |
|           STATELESS EDGE & CONTROL PLANE          |      |
|  backend/workers/                                 |      |
|  - edge + ratelimit (429 Valkey, CSP/HSTS)        |      |
|  - auth (Firebase JWT aud/iss/exp + revocation)   |      |
|  - match + control (20-CCU cap, TicketSigner,     |      |
|    F-08 single-use nonces, wake job)              |      |
|  - economy (Idempotency-Key, SERIALIZABLE)        |      |
|  - publishing (PUB-03 gate, Ed25519 manifests)    |      |
|  - moderation (MOD-05 appeals, 2-mod quorum)      |      |
|  - telemetry (zero-PII) + PokoBot (sandboxed)     |      |
+-------+-------------------+-------------------+---+      |
        |                   |                   |          |
        v                   v                   v          v
+---------------+   +---------------+   +--------------------------------------+
| DURABLE STORE |   |  WEB PORTAL   |   |    AUTHORITATIVE GAME PLANE (VPS)    |
|               |   |  web/         |   |    server/host/ (pokox_host)         |
| - Postgres    |   |  - Landing &  |   |    - WS/UDP framing (5 s deadline,   |
|   (0001-0006, |   |    SHA-256    |   |      kMaxPeersPerIp, masked frames)  |
|   immutable   |   |  - /status    |   |    - PkbAuthority + Slot ownership   |
|   audit)      |   |  - Creator    |   |    - HostRuleRunner (Mute VM, Q16.16 |
| - Valkey      |   |    Dashboard  |   |      fixed-point sim, kMaxSpeed)     |
| - R2 (bundles)|   |  - /app/mod   |   |    - Deterministic replay ring       |
| - D1 (words)  |   |  - /licenses  |   |    - Broadcast SNAP @ 30 Hz          |
| - Qdrant      |   +---------------+   +--------------------------------------+
+---------------+
```

---

## 2. Layer-by-Layer Responsibilities & Invariants

### A. Deterministic Core (`engine/`, `mute/`)
- **Simulation vs. Presentation:** `mute/` (register VM, `@state`, `hash_state`) and `engine/physics/` (Q16.16 fixed-point) are **strictly deterministic** across Windows x64 and Android arm64 (`G1`, `G2`, `poko_fp_strict_flags`).
- **Presentation Isolation:** `engine/audio/`, `engine/animation/`, and `engine/render/` (including V2.0 `G15` path-tracing/GI tiers with A-tier fallback) **never** mutate `WorldHostContext` or tick hashes.
- **Untrusted Input:** All `.pkx`, `.pkb`, `.pmes`, `.ktx2`, CBOR, and Mute bytecode inputs are bounds-checked, allocation-capped, and fuzzed under ASan/UBSan (`SEC-02`).

### B. Client Shells (`client/windows/`, `client/android/`, `studio/`)
- **Windows (`pokox.exe`):** Unified SDL3 + Vulkan/RHI runtime compositing `poko_shell` (Rust `egui` over C ABI). Demo Mode (`POKO_UI_MODE_DEMO`) exposes only `Connect`, `HUD`, and `Pause/Reconnect`; V1.0 (`POKO_UI_MODE_FULL`) removes all placeholder tabs and supports `en`/`zh`/`ar` RTL + UIA (`V1-12`).
- **Android (`PokoActivity`):** Fixed-timestep simulation decoupled from render thread via `poko_jni_bridge.cpp`; Release APK holds `>= 30 fps` (`p95 <= 33.3 ms`, `0` ANRs, `G16`).
- **Studio (`studio/`):** Visual `SceneEditor` with `run_rule_preview()`, undo/redo, deterministic `.pkx`/`.pkb` export (`V1-04`), and V2.0 `< 200 ms` Mute V2 hot-reload + sanitized SVG/HTML import (`V2-06`, `V2-09`).
- **Patcher (`client/windows/core/patcher/`):** `1,000`-point chunk resume (`G8`) with Ed25519 signature verification before apply; offline mode grants `0` Pokoins (`G9`).

### C. Authoritative Game Plane (`server/host/`, `server/net/`)
- **Zero Client Authority:** `HostServer` enforces per-slot ownership (`D22-03`), `kMaxSpeedPerTick`, arena bounds, and `> 60 Hz` flood clamping (`V1-19`).
- **Transport Hardening:** RFC 6455 masked frames (F-07), `5 s` WS handshake deadline, `kMaxPeersPerIp`, zero-amplification pre-auth drops (`SEC-01`), and XOR-FEC recovery under `5%` packet loss (`G17`).
- **Session Resume:** `TicketSigner` (`30 s` HMAC tickets) + `ReconnectFlow` single-use monotonic nonces (F-08).

### D. Stateless Control Plane, Storage & Cron Jobs (`backend/`)
- **Strict Separation:** `backend/workers/*` handle HTTP/Edge auth, rate limiting (`429` via Valkey), matchmaking (`kPlatformCcuCap = 20`, `G11`), economy (`SERIALIZABLE` Postgres ledger + unique `Idempotency-Key`, `G10`), publishing (`PUB-03` + Ed25519, `G12`), and moderation (2-moderator quorum, `G13`).
- **Cron Jobs (`backend/jobs/`):** `wake` (`< 10 s` cold slot), `reconcile` (`sev0` on any `SUM(delta) != 0`), `r_compute`, `replay_flush`, `gdpr_erasure` (anonymizes `user_id` while preserving `SUM(delta) == 0`), and `backups` (`RPO <= 5 min`, `RTO <= 15 min`).
- **AI & LiveOps (`OPS-01`–`OPS-02`):** `PokoBot` is sandboxed with zero access to JWTs, ledger, or mod overrides; Qdrant discovery filters out `taken_down` games (`resolve_live()`); telemetry is strictly zero-PII.

### E. Web Portal & Legal Compliance (`web/`, `NOTICE.txt`)
- **Public & Authenticated Surfaces:** HTTPS download mirror with SHA-256 checksums (`WEB-01`), cached `/status` (`WEB-02`), Firebase JWT + `HttpOnly; Secure; SameSite=Lax` + CSRF (`WEB-03`), Creator Dashboard requiring `Device` trust (`G5`, `WEB-04`), and Moderator Console requiring `Step-Up` + 2-mod approval (`G13`, `WEB-05`).
- **Compliance:** `NOTICE.txt` ships in Windows ZIP, Android APK, and `/licenses` (`V1-17`); automated OWASP/CSP/HSTS scan passes with `0` high/critical findings (`WEB-06`).

---

## 3. Evolution Path (`Dec 22` → `V1.0` → `V2.0`)

| Phase | Core Goal | Key Architectural Unlock |
|---|---|---|
| **Dec 22 Demo (`Wave 0`)** | 2-PC playable 4P arena | `DemoLoop` WASD + `Poko.pmes` + `SessionClient` + `poko_shell` Demo Mode + `Play.bat` |
| **V1.0 (`Waves 1–6`)** | Production Windows + Android + VPS + Web | Unified `pokox.exe`, Slices A & B, visual Studio, `backend/` control plane, `wss://`, `G1`–`G18` |
| **LiveOps (`Wave 7`)** | Scale, AI discovery & DR | `PokoBot`, Qdrant discovery, seasonal events, `1,200 CCU` autoscale, DB failover drills |
| **V2.0 (`Wave 8`)** | Cross-play, marketplace & next-gen | Multi-region sharding, cross-slot migration, Order Book V2, Path Tracing/VR, Mute V2, Windows↔Android cross-play |
