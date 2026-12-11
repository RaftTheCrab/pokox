# 21 — Durable Persistence, Migrations & Backup/Restore Spec

**Goal:** Bridge the verified in-memory domain stores (`InMemoryAccountStore`, `EconomyLedger`, `ReleaseRegistry`, `ModerationAudit`) to durable, crash-safe production storage without losing determinism in unit tests.

## 1. Repository / Storage Interface Pattern

Every server domain keeps its **pure in-memory implementation** for fast, deterministic unit testing (`ctest`), behind a narrow persistence adapter for production:

| Domain | In-Memory Store | Production Store (V1.0) | Consistency Requirement |
|---|---|---|---|
| **Identity & Trust** | `InMemoryAccountStore` | PostgreSQL (or SQLite WAL for single-node) | Serializable/ACID for `step_up` & revocation |
| **Economy Ledger** | `poko::economy::Ledger` | PostgreSQL `SERIALIZABLE` + unique `idem_key` index | **Strict double-entry conservation (`G10`)** |
| **Publishing & Releases** | `ReleaseRegistry` | PostgreSQL + content-addressed object store (`object_store`) | Atomic word-pointer swap (`PUB-04`); immutable `AuditEvent` |
| **Moderation & Appeals** | `ModerationStore` | PostgreSQL append-only `audit_events` + S3/object-store replay clips | No `DELETE`/`UPDATE` on audit rows (`G13`) |
| **Matchmaker** | `SlotRegistry`, `MatchQueue` | Ephemeral in-memory (rebuilt from slot heartbeats on restart) | TTL expiry (`expire()`) handles dead slots automatically |

## 2. Schema Migrations (`PUB-07` / SQL)

- All SQL schema changes are forward-only numbered migrations (`0001_init.sql`, `0002_...`).
- CI runs migration up + conservation/integrity check on a seeded database before deploy.

## 3. Backups & Restore Drills

- **Automated snapshots:** Hourly WAL archiving + daily full encrypted snapshot to off-box object storage.
- **Restore drill:** Monthly (and pre-V1.0 launch) automated restore into a staging DB verifying:
  - `SUM(ledger_rows.delta) == 0` (`G10`).
  - All published `ReleaseRegistry` manifest signatures verify (`G12`).
