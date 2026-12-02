> **PRE-LAUNCH (NOT FINAL).** Not legal advice. See [`docs/plan/20-legal-privacy.md`](../plan/20-legal-privacy.md) and [`Data-Map.md`](Data-Map.md).

# Privacy Policy

**Effective Date:** `2026-12-02 (Pre-Launch)`  
**Last Updated:** `2026-12-02`  
**Version:** `0.1-pre-launch (Not Final)`

This Privacy Policy explains how **Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**") collects, uses, stores, shares, and protects personal data when you use **PokoX**, **Poko Studio**, **Poko Mod**, and related services (the "**Platform**").

For children under the age of 13 (or higher applicable digital consent age), please also review our [Children's Privacy Notice](Childrens-Privacy-Notice.md).

---

## 1. Data Controller & Privacy Contact

- **Operator:** Project Poko
- **Privacy Contact:** `pokox.commercial@gmail.com`

---

## 2. Information We Collect, Storage, and Retention

We follow a strict **one source of truth per fact** architecture. The table below summarizes each category of data we process, where it is stored, how long it is retained, and the rights available to you:

| Data Category | Primary Store | Retention Period | User Rights |
|---|---|---|---|
| **Identity & Contact** (user ID, email, phone, age tier) | Firebase Auth & PostgreSQL (Aiven) | Account life + **30 days** | Access, correct, delete |
| **Ledger Entries** (Pokoins & share transactions) | PostgreSQL (Aiven) | **Permanent** (pseudonymized on account deletion) | Export; no erasure (ledger conservation) |
| **Device Fingerprints** (anti-fraud & moderation keys) | PostgreSQL (Aiven) | **90 days** after revocation | Delete on request (subject to active ban-evasion holds) |
| **Replay Rings** (simulation inputs & snapshots) | Cloudflare R2 | **30 days** | Delete unless preserved as active case evidence |
| **Moderation Cases & Audit Logs** | PostgreSQL (Aiven) + daily R2 export | **Permanent** | Appeal; redact PII where not required for audit |
| **Chat Messages** | PostgreSQL / Firestore | **30 days** | Delete on request |
| **Error Telemetry** (crash & release diagnostics) | Sentry | **90 days** | Opt-in only; **disabled** for minors and guests |
| **`.pk` Source Mirrors** (developer repositories) | GitHub | Account life | Delete on request |
| **Release Manifests & Word Registry** | Cloudflare D1 | Permanent | Public metadata; contains no PII |
| **`.pkx` Content Chunks** | Cloudflare R2 | Life of published release | Takedown removes live pointers |
| **Ephemeral State** (rate limits, queues, wake locks) | Upstash (Valkey) | Minutes to hours | Reconstructible; no persistent PII |
| **Mute Library Semantic Index** | Qdrant Cloud | Account life | Delete on request |

*Note on Guest Mode:* Guest sessions run cached single-player locally, collect no online identity data, and have telemetry disabled.

---

## 3. Privacy by Design (Technical Controls)

Our architecture enforces the following privacy protections by default:

1. **OS Keystore Credentials:** Authentication refresh tokens are stored exclusively in the operating system keystore (Windows Credential Manager or Android Keystore) and are never written to plaintext logs.
2. **Deterministic Simulation Isolation:** No wall clock is reachable from **Mute** simulation code, preventing timing-based fingerprinting inside games.
3. **Economy-Free Replays:** Replay rings exclude inventory and economy fields.
4. **Moderator Anonymity:** Moderator identities are never exposed to players; enforcement notices use standardized reason codes and case references only.
5. **Zero Ad Tracking:** We do not sell personal data, run third-party ad trackers, or perform behavioral ad profiling.
6. **Minimal Opt-In Telemetry:** Telemetry is strictly opt-in for eligible adult accounts, disabled for minors and guests, and never contains positional history, chat content, or authentication tokens.
7. **Server-Side Age Gates:** Age and capability gates are enforced server-side, never trusted from the client.

---

## 4. How We Use Personal Data & Lawful Bases

We process personal data only where we have a valid legal basis:

- **Performance of a Contract (Terms of Service):** Account authentication, multiplayer session routing, `.pkx` content delivery, double-entry ledger accounting, and developer publishing.
- **Legitimate Interests:** Preventing fraud, Sybil farming, market manipulation, and ban evasion; securing the Platform; and enforcing our Community Guidelines (balanced against your privacy rights).
- **Legal Obligation:** Complying with DMCA takedowns, mandatory child-safety reporting, tax/audit obligations, and lawful government requests.
- **Consent:** Optional error telemetry (opt-in) and verifiable parental consent for under-13 accounts. You may withdraw consent at any time.

---

## 5. Account Deletion and Ledger Pseudonymization

You may request deletion of your account at any time via `pokox.commercial@gmail.com` (or in-app account settings).

- **30-Day Scrub:** Personally identifiable information (name, email, phone, and profile metadata) is scrubbed **30 days** after deletion confirmation.
- **Permanent Ledger Conservation:** To preserve the mathematical integrity and conservation of the double-entry Pokoins and share ledger, historical ledger rows are **not erased**; instead, upon deletion your account identifier on those rows is replaced with a **one-way hashed user ID** (pseudonymized).

---

## 6. Sub-Processors and International Transfers

We use third-party infrastructure providers (including Aiven, Cloudflare, Google Firebase, Hugging Face, Edgegap, GitHub, Upstash, Qdrant Cloud, Cloudinary, and Sentry) to operate the Platform, as listed in our [Third-Party Services & Vendors](Vendor-DPA-Checklist.md) inventory.

Where personal data is transferred outside your jurisdiction (including transfers from the EEA/UK):
- **GDPR / UK GDPR:** Transfers rely on Standard Contractual Clauses (SCCs) or applicable adequacy decisions.
- **PIPL (PRC):** Where applicable, PRC user data is region-pinned, and any cross-border transfer requires separate consent and documented transfer assessments.

---

## 7. Your Regional Privacy Rights

Depending on where you live, you may have the following rights:

- **GDPR / UK GDPR (EEA & UK):** Right to access, rectify, erase (subject to ledger conservation), restrict, or object to processing; right to data portability; right to withdraw consent; and right to lodge a complaint with your local supervisory authority. We notify relevant authorities of qualifying data breaches within **72 hours**.
- **CCPA / CPRA (California):** Right to know what personal information is collected, right to delete, right to correct, and right to non-discrimination. **We do not "sell" or "share" personal information** for cross-context behavioral advertising.
- **COPPA (United States):** Parents/guardians of children under 13 have the right to review, delete, and refuse further collection of their child's personal information.
- **PIPL (People's Republic of China):** Right to know, decide, access, copy, correct, supplement, and delete personal information, and to withdraw separate consent.

To exercise any of these rights, contact `pokox.commercial@gmail.com`. We will verify your identity and respond within the statutory timeframe (typically 30–45 days).

---

## 8. Security & Incident Response

We protect data using TLS encryption in transit, OS keystore token storage, hardware-key elevation for moderators, and role-scoped access controls. In the event of a personal data breach, we follow our incident response runbook with a **72-hour** regulatory notification clock where required.

---

## 9. Changes to This Policy

We will post updates to this Privacy Policy with a revised "Last Updated" date and notify users of material changes before they take effect.
