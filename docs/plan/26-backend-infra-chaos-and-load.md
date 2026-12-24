# 26 — Backend Infrastructure, Observability & Chaos/Load Testing

**Scope:** `backend/infra/`, `backend/observability/`, and `backend/tests/`.

---

## 1. Infrastructure as Code (`backend/infra/`)

- **Containers (`infra/docker/`):**
  - Minimal distroless/Debian runtime image for `pokox_host` (`non-root` UID, read-only rootfs, `--secret` via mounted `0600` secret).
  - Separate containers for `workers/*` and `jobs/*`.
- **Orchestration (`infra/k8s/`, `infra/edgegap/`):**
  - Game servers (`pokox_host`) scheduled per-region via Edgegap / Kubernetes GameServer pods with UDP `7777` + WS `7778` behind `infra/tls` (`wss://` termination).
  - Control-plane workers auto-scale horizontally on CPU/RPS.
- **Terraform & DNS (`infra/terraform/`, `infra/dns/`, `infra/secrets/`):**
  - Reproducible provisioning for staging & production VPCs, Postgres, Valkey, R2 buckets, D1, DNS records, and KMS/Vault secrets policies (`idn-08` rotation).

## 2. Observability & Alerting (`backend/observability/`)

- **Severity Tiers (`alerts/sev0`–`sev3/`):**
  - **SEV-0 (Immediate page):** `reconcile` detects non-zero ledger conservation diff (`G10`), `pokox_host` crash loop, or suspected auth/ticket bypass (`idn-07` kill-switch).
  - **SEV-1 (15 min):** `wss://` 5xx rate `> 5%`, `pokox_host` tick `p99 > 33 ms`, or all platform slots saturated (`20/20`) with `wake` failing.
  - **SEV-2 / SEV-3:** Elevated `ERR` rate, slow Postgres queries, backup lag.
- **Dashboards & Traces (`dashboards/`, `traces/`):** OpenTelemetry trace propagation from `workers/edge` → `workers/match` → Postgres/Valkey.

## 3. Backend Test Matrix (`backend/tests/`)

| Suite | Target | Pass Criteria |
|---|---|---|
| **Unit (`tests/unit/`)** | `jobs/*`, `workers/*`, `storage/*` | `pytest` / CTest 100% pass (including `test_gdpr_erasure.py`, `test_age_gate.py`, `test_takedown_gate.py`) |
| **Integration (`tests/integration/`)** | Real Postgres 18.6 + Valkey + R2 localstack | `migrate.sh` idempotent; `idem_key` double-credit blocked; 2-mod audit immutable |
| **Load (`tests/load/`)** | Control plane + `pokox_host` | `1,000` concurrent `allocate` req/s; `20` CCU per slot @ `30 Hz` (`p99 tick < 20 ms`); `100`-trader exchange burst (`G14`) |
| **Chaos (`tests/chaos/`)** | `cold_start/`, `failover/`, `outage/` | Cold slot wakes `< 10 s`; Valkey restart recovers via Postgres; `pokox_host` drop triggers client `RECONNECT` (`F-08`) within `30 s` |
