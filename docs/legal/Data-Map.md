> **PRE-LAUNCH (NOT FINAL) (LEG-03).** See [`docs/plan/20-legal-privacy.md`](../plan/20-legal-privacy.md) and [`Privacy-Policy.md`](Privacy-Policy.md).

# Data Map (LEG-03)

**Last Updated:** `2026-12-02`  
**Version:** `0.1-pre-launch (Not Final)`  
**Owner:** `Project Poko Engineering`

This document is the canonical inventory of personal and operational data processed by **PokoX**, **Poko Studio**, and **Poko Mod**. Architecture principle: **one source of truth per fact**. Ephemeral caches (Valkey/Redis) are reconstructible at any time; authoritative balances live only in PostgreSQL.

---

## 1. Data Inventory

| Data Category | Store / Vendor | Plane | Retention | Deletion / DSR Behavior |
|---|---|---|---|---|
| **Identity, email, phone, age tier** | Firebase Auth & PostgreSQL (Aiven) | Control | Account life + 30 days | Access, correct, delete (scrubbed after 30d) |
| **Ledger entries** (Pokoins & shares) | PostgreSQL (Aiven) | Control | Permanent | Export; no erasure (pseudonymized via hashed `userId` on deletion) |
| **Device fingerprints** | PostgreSQL (Aiven) | Control | 90 days after revocation | Delete on request (unless held for active ban-evasion prevention) |
| **Replay rings** | Cloudflare R2 | Moderation / Game | 30 days | Delete on request unless locked as active case evidence |
| **Moderation cases & audit rows** | PostgreSQL (Aiven) + daily R2 export | Control / Moderation | Permanent | Appeal; redact PII where not required for audit integrity |
| **Chat messages** | PostgreSQL / Firestore | Control | 30 days | Delete on request |
| **Error telemetry** | Sentry | Control | 90 days | Opt-in only (disabled for minors/guests); delete on request |
| **`.pk` source mirrors** | GitHub | Control | Account life | Delete on request |
| **Release manifests & word registry** | Cloudflare D1 | Control | Permanent | Public metadata; contains no PII |
| **`.pkx` content chunks** | Cloudflare R2 | Control / CDN | Life of published release | Takedown moves live pointers and invalidates caches |
| **Rate limits, queues, wake locks** | Upstash (Valkey) | Control | Minutes to hours | Reconstructible ephemeral state; no DSR required |
| **Mute Library semantic index** | Qdrant Cloud | Control | Account life | Delete on request |

---

## 2. Architecture by Plane

- **Control Plane:** Identity, entitlement, inventory, marketplace/exchange, moderation reports, and chat. Communicates over TCP/TLS through Cloudflare Workers to the platform backend.
- **Game Plane:** Player inputs and simulation snapshots over UDP/QUIC with uWebSockets binary fallback. Carries **no** ledger balances or chat content.
- **Moderation View:** Read-only projection over Firestore live rows, D1 manifests, R2 replay blobs, and PostgreSQL cases. Moderators cannot mutate ledger history or edit replay blobs.

---

## 3. Built-In Privacy Controls

- **Keystore-Only Tokens:** Refresh tokens reside exclusively in Windows Credential Manager or Android Keystore.
- **No Wall Clock in Sim:** `Mute` simulation code cannot access wall-clock time.
- **Economy-Free Replays:** Replay rings exclude inventory and economy fields.
- **Hidden Moderator Identity:** Notices expose reason codes and case IDs only.
- **No Ad Tracking:** Zero ad SDKs, zero cross-app tracking, opt-in telemetry only.
- **Server-Side Age Gates:** Under-13 and 13–17 restrictions enforced exclusively server-side.

---

## 4. Deletion & Pseudonymization Behavior

When a user deletes their account:
1. A 30-day grace/scrub window begins, after which PII (email, phone, display identifiers) is permanently scrubbed from Firebase Auth and PostgreSQL.
2. Historical double-entry ledger rows remain in PostgreSQL with the user's ID replaced by a one-way cryptographic hash so total Pokoins/share conservation remains mathematically provable.
3. This behavior is explicitly disclosed in the [Privacy Policy](Privacy-Policy.md) and [Virtual Currency and Refund Terms](Virtual-Currency-and-Refund-Terms.md).
