# 25 — Backend Storage Layers & Background Jobs Spec

**Scope:** `backend/storage/` and `backend/jobs/`.

---

## 1. Storage Architecture (`backend/storage/`)

### 1.1 PostgreSQL (`storage/postgres/`)
- **Migrations (`0001`–`0007` via `migrate.sh`):**
  - `0001_accounts_games.sql`: users, devices, games, assets.
  - `0002_ledger_balances.sql`: double-entry Pokoins ledger with unique `idem_key` guard (`G10`).
  - `0003_cases_audit.sql` & `0004_moderation_keys.sql`: moderation cases, 2-mod approvals, API keys.
  - `0005_audit_immutable.sql`: triggers/permissions blocking `UPDATE`/`DELETE` on audit rows (`G13`).
  - `0006_legal_compliance.sql`: consent, age-gate, and deletion/anonymization tombstones (`20-legal-privacy-and-compliance.md`).
  - `0007_exchange.sql`: exchange/market tables.
  - *Consolidation note:* Portal migrations currently bundled in `frontend/server/migrations/0003–0012` should be merged into `backend/storage/postgres/migrations/` after `0007` under one migration runner.
- **Connection pooling:** PgBouncer transaction pooling (`pools/`) with `SERIALIZABLE` isolation for economy & atomic release swaps.

### 1.2 Valkey / Redis (`storage/valkey/`)
- **Sliding-window rate limits (`ratelimit/`):** Per-IP and per-user counters for `workers/ratelimit`.
- **Ephemeral matchmaker & revocation cache:** Active slot heartbeats (TTL `30 s`), `MatchQueue`, and JWT revocation bloom/set (`revocation_gate_test.cpp`).

### 1.3 Cloudflare R2 / S3 Object Storage (`storage/r2/`)
- **Content-addressed buckets:**
  - `poko-assets-prod`: `.pkx`, `.pmes`, `.ktx2`, `.mute`, and signed chunked installers (`G8`, `PUB-01`–`09`), served via CDN with immutable `Cache-Control: public, max-age=31536000, immutable`.
  - `poko-replays-prod`: compressed deterministic replay clips (`replay_flush`), lifecycle rule expires unflagged clips after `30 days`, keeps flagged/moderation clips indefinitely.
  - `poko-backups-prod`: encrypted Postgres WAL + daily snapshots (retained `90 days`).

### 1.4 Cloudflare D1 (`storage/d1/`) & Qdrant (`storage/qdrant/`)
- **D1 (`0001`–`0006` in `storage/d1/schema/`):** Global unique release word registry (`0001_word_reservations.sql`), release registry (`0002`), takedowns (`0003`), display metadata (`0004`), asset manifest (`0005`), and immutable release audit (`0006`).
- **Qdrant (`collections/`):** Optional V2.0 semantic/tag search for the Creator Marketplace & Discovery rows (`DiscoveryRows`).

---

## 2. Background Jobs (`backend/jobs/`)

| Job | Schedule / Trigger | Responsibility |
|---|---|---|
| **`wake/`** | On-demand (`Cold` slot pick) | Provisions/wakes a `pokox_host` container/VM on Edgegap/K8s and waits for first `/dev/slot/heartbeat` |
| **`r_compute/`** | Weekly cron | Runs deterministic economy simulation (`server/economy/sim`) to compute & publish sink/exchange rates |
| **`reconcile/`** | Hourly cron | Verifies `SUM(ledger_rows.delta) == 0` (`G10`) and alerts `sev0` immediately on any discrepancy |
| **`replay_flush/`** | Continuous / match end | Uploads compressed input replay rings from `pokox_host` to `storage/r2` |
| **`pkb_retention/`** | Daily cron | Enforces schema/snapshot retention & prunes expired session tombstones |
| **`audit_export/`** | Daily cron | Exports signed, append-only `AuditEvent` bundles to cold archive |
| **`gdpr_erasure/`** | On user request (`gdpr_erasure.py`) | Anonymizes PII across Postgres/Firestore/R2 while preserving `G10` ledger conservation |
| **`backups/`** | Hourly WAL + daily full | Snapshots Postgres + verifies restore checksums |
| **`cleanup/`** | Daily cron | Garbage-collects unreferenced R2 chunks and expired staging artifacts |
| **`mirrors/`** | On publish (`source-mirror.yml`) | Mirrors published words to public GitHub Releases (`PUB-09`) |
