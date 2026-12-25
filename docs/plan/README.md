# PokoX Execution Plan (Dec 22 Demo → Stable V1.0 → Web → V2.0)

This directory is the **active forward plan** for Project Poko starting from **2026-12-11**.  
All original subsystem specifications, the legacy 313-row work queue, and early milestone notes are archived in [`old/`](old/README.md) as technical reference.

## Structure

### Baseline & End-State
- [`00-current-baseline.md`](00-current-baseline.md) — Verified state of the codebase, builds, tests, and real remaining gaps.
- [`32-target-architecture-and-end-state.md`](32-target-architecture-and-end-state.md) — Master target topology, layer responsibilities, trust boundaries, and Dec 22 → V1.0 → V2.0 evolution path.

### Part 1 — December 22 Playable Demo (Friends & Family)
- [`01-dec22-demo-overview.md`](01-dec22-demo-overview.md) — Scope, cut list, architecture, and "done when" acceptance for a real playable build.
- [`02-dec22-playable-client.md`](02-dec22-playable-client.md) — Wiring WASD + mouse orbit + `Poko.pmes` + `SessionClient` multiplayer into `pokox_demo_window`.
- [`03-dec22-minimal-ui.md`](03-dec22-minimal-ui.md) — Replacing placeholder tabs with a finished 3-screen `poko_shell` UI over the viewport + zero-CLI packaging.

### Part 2 — Final Stable Version 1.0 (Production Client, Server & Ops)
- [`04-v1-stable-overview.md`](04-v1-stable-overview.md) — V1.0 milestones, release criteria, and gate sign-off plan.
- [`05-v1-games-and-studio.md`](05-v1-games-and-studio.md) — Slice A (*Poko Bakery*), Slice B (*Poko Playground*), visual Studio editor, and unified `pokox.exe`.
- [`06-v1-android-and-g16.md`](06-v1-android-and-g16.md) — Android Slice A native render loop, touch input, and 30 fps hardware verification (`G16`).
- [`07-v1-infra-security-and-g18.md`](07-v1-infra-security-and-g18.md) — Production VPS/TLS (`wss://`), live updater/publisher lane, and `PENT-01`–`07` (`G18`).
- [`09-v1-economy-and-exchange.md`](09-v1-economy-and-exchange.md) — Server-authoritative faucets/sinks, `G10` conservation, and `G14` atomic Exchange.
- [`10-v1-moderation-and-trust.md`](10-v1-moderation-and-trust.md) — Trust tiers (`G5`), `MOD-05`, replay clips, and 2-moderator audit (`G13`).
- [`11-v1-ui-localization-a11y.md`](11-v1-ui-localization-a11y.md) — Full client navigation, `en`/`zh`/`ar` RTL localization (`LOC-01`–`09`), and UIA/TalkBack accessibility.
- [`12-v1-test-and-ci-matrix.md`](12-v1-test-and-ci-matrix.md) — Automated test, `/W4 /WX`, ASan, `clippy`, soak, Android, and CI/CD release matrix.
- [`13-v1-agent-protocol-and-boundaries.md`](13-v1-agent-protocol-and-boundaries.md) — Parallel AI agent lanes (`A`–`F` + `Coordinator`), hard invariants, and mandatory verification gates.
- [`14-v1-release-and-ops-runbook.md`](14-v1-release-and-ops-runbook.md) — Reproducible Windows, Android, and Linux VPS release & rollback runbook.
- [`18-audio-animation-and-polish.md`](18-audio-animation-and-polish.md) — Presentation-only SDL3 audio mixer, `Poko.pmes` animation, and game feel.
- [`19-observability-telemetry-and-incident-response.md`](19-observability-telemetry-and-incident-response.md) — Zero-PII JSON logging, alert thresholds, crash dumps, and incident runbook.
- [`20-legal-privacy-and-compliance.md`](20-legal-privacy-and-compliance.md) — Privacy/deletion, DMCA/takedown, and third-party license notices (`NOTICE.txt`).
- [`21-database-persistence-and-backups.md`](21-database-persistence-and-backups.md) — Durable SQLite/PostgreSQL storage adapters, migrations, and backup/restore drills.

### Part 2B — Backend Control Plane, Storage & Infra (`backend/`)
- [`24-backend-control-plane-and-workers.md`](24-backend-control-plane-and-workers.md) — Stateless HTTP/Edge workers (`auth`, `match`, `economy`, `publishing`, `moderation`, `ratelimit`, `routing`) separate from `pokox_host`.
- [`25-backend-storage-and-jobs.md`](25-backend-storage-and-jobs.md) — PostgreSQL `0001`–`0006` migrations, Valkey rate limits/cache, R2 content-addressed buckets, D1 words, and background cron jobs (`wake`, `reconcile`, `gdpr_erasure`).
- [`26-backend-infra-chaos-and-load.md`](26-backend-infra-chaos-and-load.md) — Docker/K8s/Edgegap/Terraform IaC, `sev0`–`sev3` alerts, and backend unit/integration/load/chaos test suites.
- [`31-disaster-recovery-and-scale-testing.md`](31-disaster-recovery-and-scale-testing.md) — RPO/RTO targets, 1,000+ CCU autoscaling math, and quarterly game-day chaos drills.

### Part 2C — Security, Anti-Hack, Anti-DDoS & Pentesting
- [`15-security-threat-model-and-tests.md`](15-security-threat-model-and-tests.md) — Per-component security controls (network, VM, parsers, economy, web) and full security test matrix.
- [`22-anti-cheat-and-server-authority-deep-dive.md`](22-anti-cheat-and-server-authority-deep-dive.md) — Velocity/bounds clamping, anti-macro heuristics, and deterministic replay verification.
- [`27-anti-ddos-and-edge-defense.md`](27-anti-ddos-and-edge-defense.md) — L3/L4 SYN/UDP flood defense, zero-amplification rules, Slowloris/WS timeouts, Valkey rate limits, and load shedding.
- [`28-pentest-playbook-and-anti-hack.md`](28-pentest-playbook-and-anti-hack.md) — Full 7-domain pentest playbook (`PENT-01`–`07`, OWASP, fuzzing, anti-cheat/tampering) for `G18`.

### Part 3 — Website & Web Portal
- [`16-website-and-web-portal.md`](16-website-and-web-portal.md) — Public download/status site, creator/moderator dashboard, and web security controls.

### Part 4 — Version 2.0 Future Expansion
- [`17-v2-roadmap-and-expansion.md`](17-v2-roadmap-and-expansion.md) — V2.0 features (path tracing, VR, multi-region matchmaker, cross-slot migration, cross-play, Order Book v2, payouts, SVG/HTML Studio import).
- [`23-creator-sdk-and-mute-v2.md`](23-creator-sdk-and-mute-v2.md) — Mute V2 (`let`/loops/structs), Studio hot-reload, and creator starter templates.
- [`29-ai-features-poko-bot-and-discovery.md`](29-ai-features-poko-bot-and-discovery.md) — Sandboxed `PokoBot` support assistant and Qdrant semantic game discovery.
- [`30-liveops-events-seasons-and-analytics.md`](30-liveops-events-seasons-and-analytics.md) — Server-scheduled seasonal events, cross-game achievements, and zero-PII analytics.

### Execution Queue
- [`08-execution-queue.md`](08-execution-queue.md) — Ordered, dependency-tracked task queue (`V1-01`–`V1-19`, `BE-01`–`BE-06`, `SEC-01`–`SEC-02`, `WEB-01`–`WEB-06`, `OPS-01`–`OPS-03`, `V2-01`–`V2-11`; the `D22-*` demo rows were deselected 2026-12-25) with exact files and verification commands.
- [`35-v1-production-audit-and-moves.md`](35-v1-production-audit-and-moves.md) — 2026-12-25 production-readiness audit summary (per-row verdicts, top gaps) and the move-by-move V1.0 execution plan with owners.

## Reference Archive
- [`old/`](old/README.md) — Original design specs (`00`–`31`), legacy queue (`02-work-queue.md`), and gate definitions (`01-roadmap-and-gates.md`).
