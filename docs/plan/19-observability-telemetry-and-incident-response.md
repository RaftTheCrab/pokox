# 19 — Observability, Telemetry, Crash Reporting & Incident Response

**Goal:** Know immediately when `pokox_host`, the web portal, or client builds crash, lag, or come under attack—without collecting invasive PII.

## 1. Structured Logging (Zero PII)

- **Format:** JSON lines (`timestamp`, `level`, `component`, `build_version`, `session_id`, `event`, `detail`).
- **Forbidden in logs:** Never log raw Firebase JWTs, ticket secrets, `frame_key`s, `nonce`s, passwords, or raw email addresses.
- **Rotation:** `systemd` / `journald` or logrotate on VPS (max `100 MB` x `7` files).

## 2. Metrics & Alert Thresholds

| Metric | Source | Warning Threshold | Critical Alert |
|---|---|---|---|
| `pokox_host_tick_duration_ms` | `pokox_host` | `p95 > 20 ms` (30 Hz budget = `33.3 ms`) | `p99 > 33 ms` |
| `pokox_host_active_ccu` | `SlotRegistry` | `>= 18 / 20` per slot | `20 / 20` sustained > 5 min (wake/scale) |
| `pokox_host_err_rate` | `handle_text` / `handle_game_frame` | `> 10 / sec` | `> 100 / sec` (possible flood/exploit) |
| `pokox_economy_conservation_diff` | `server/economy` | Any non-zero diff | **Immediate halt (`!= 0`)** |
| `web_http_5xx_rate` | Web / Reverse proxy | `> 1%` | `> 5%` |

## 3. Crash Reporting (`engine/foundation/crash_report`)

- **Windows/Android:** Capture minidump / stack trace + `poko_build_version` + OS/GPU tier on unhandled crash (`pokox_crash_report_test`).
- **Privacy:** User opt-in prompt before uploading crash dumps; strip user file paths (`C:\Users\<name>\...`) before transmission.

## 4. Incident Response Runbook

1. **Detect:** Alert fires (or `G10` conservation diff / `PENT` anomaly).
2. **Contain:**
   - If active auth/ticket exploit: rotate `POKO_TICKET_SECRET` (`old/idn-08-key-rotation-drill.md`) and/or activate `idn-07` kill-switch (`old/idn-07-kill-switch-test.md`).
   - If economy duplication exploit: freeze Exchange/faucet endpoints (`server/economy`) while preserving read-only ledger audit.
   - If bad release: roll back `PUB-07` live pointer to previous signed word (`version_routing`).
3. **Post-mortem:** Add a regression test + ASan/red-team check before re-enabling.
