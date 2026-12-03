# Privacy Policy

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

This Privacy Policy explains how **Project Poko** (operated from the Republic of the Philippines; "**PokoX**", "**we**", "**us**", or "**our**") collects, uses, stores, shares, and protects personal data when you use **PokoX**, **Poko Studio**, **Poko Mod**, and related services (the "**Platform**").

For users under 13 (or the higher applicable digital consent age in their jurisdiction), please also review our [Children's Privacy Notice](Childrens-Privacy-Notice.md). In v1, online accounts are restricted to users aged **13 and older**; younger users may only use offline Guest Mode.

---

## 1. Data Controller & Privacy Contact

- **Operator:** Project Poko (Republic of the Philippines)
- **Privacy Contact:** `privacy@pokox.dpdns.org`
- **General Support:** `support@pokox.dpdns.org`

---

## 2. Information We Collect, Storage, and Retention

We follow a strict **one source of truth per fact** architecture. The table below summarizes each category of data we process, where it is stored, how long it is retained, and the rights available to you:

| Data Category | Primary Store | Retention Period | User Rights |
|---|---|---|---|
| **Identity & Contact** (`userId`, email, phone OTP, age tier, trust level) | Firebase Auth & PostgreSQL (Aiven / Layerbase) | Account life + **30 days** | Access, correct, delete |
| **Ledger Entries** (Pokoins & share transactions) | PostgreSQL (Aiven) | **Permanent** (pseudonymized on account deletion) | Export; no erasure (ledger conservation) |
| **Device Keys & Fingerprints** (`deviceId`, `devicePubkey`, anti-fraud & moderation keys, hashed recovery codes) | PostgreSQL (Aiven / Layerbase) + OS Keystore | **90 days** after revocation | Delete on request (subject to active ban-evasion holds) |
| **Replay Rings** (simulation inputs & snapshots) | Cloudflare R2 | **30 days** | Delete unless preserved as active case evidence |
| **Moderation Cases & Audit Logs** | PostgreSQL (Aiven) + daily R2 export | **Permanent** | Appeal; redact PII where not required for audit |
| **Chat Messages** | PostgreSQL / Firestore | **30 days** | Delete on request |
| **Error Telemetry & Traces** (crash diagnostics, operational logs) | Sentry & Axiom | **90 days** | Opt-in only for client telemetry; **disabled** for minors and guests |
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
8. **Granular Opt-In Controls:** Beyond error telemetry, the following features are strictly opt-in (defaulting to off/private):
   - **Online Presence & "Currently Playing" Status:** Live presence and active game visibility to friends or lobbies.
   - **Chat & Voice Features:** Global or lobby text and voice chat (disabled/muted by default for 13–17 accounts or until enabled).
   - **New-Device Sign-In Alerts:** Email notifications whenever a new `devicePubkey` binds to your account.
   - **Public Creator Attribution & `.pk` Source Mirroring:** Displaying your public handle on published games or mirroring `.pk` source code to GitHub.
   - **Policy & Release Changelog Notices:** Non-marketing email notifications for major platform updates or policy changes.

---

## 4. How We Use Personal Data & Lawful Bases

We process personal data only where we have a valid legal basis:

- **Performance of a Contract (Terms of Service):** Account authentication, multiplayer session routing, `.pkx` content delivery, double-entry ledger accounting, and developer publishing.
- **Legitimate Interests:** Preventing fraud, Sybil farming, market manipulation, and ban evasion; securing the Platform; and enforcing our Community Guidelines (balanced against your privacy rights).
- **Legal Obligation:** Complying with copyright takedown requests, mandatory child-safety reporting, tax/audit obligations, and lawful government requests.
- **Consent:** Optional error telemetry (opt-in for eligible adult accounts), online presence visibility, chat/voice participation, new-device sign-in alerts, public creator attribution / `.pk` GitHub mirroring, and non-marketing policy/changelog emails. Under-13 online accounts (and verifiable parental consent workflows) are **disabled in v1**; users under 13 may only use offline Guest Mode. You may withdraw consent at any time.

---

## 5. Account Deletion and Ledger Pseudonymization

You may request deletion of your account at any time via `privacy@pokox.dpdns.org` (or in-app account settings).

- **30-Day Scrub:** Personally identifiable information (name, email, phone, and profile metadata) is scrubbed **30 days** after deletion confirmation.
- **Permanent Ledger Conservation:** To preserve the mathematical integrity and conservation of the double-entry Pokoins and share ledger, historical ledger rows are **not erased**; instead, upon deletion your account identifier on those rows is replaced with a **one-way hashed user ID** (pseudonymized).

---

## 6. Sub-Processors and International Transfers

We use third-party infrastructure providers (including Aiven, Cloudflare, Google Firebase, Hugging Face, Edgegap, GitHub, Upstash, Qdrant Cloud, Cloudinary, Sentry, Axiom, and Layerbase) to operate the Platform, as listed in our [Third-Party Services & Vendors](Vendor-DPA-Checklist.md) inventory.

Where personal data is transferred outside your jurisdiction (including transfers from the EEA, UK, or Brazil):
- **GDPR / UK GDPR:** Transfers rely on European Commission Standard Contractual Clauses (**SCCs**), the UK International Data Transfer Addendum (**IDTA**), or applicable adequacy decisions.
- **Brazil (LGPD) & Other Jurisdictions:** Cross-border transfers follow applicable standard contractual clauses, adequacy determinations, or statutory safeguards.
- **PIPL (PRC):** Where applicable, PRC user data is region-pinned, and any cross-border transfer requires separate consent and documented transfer assessments.

---

## 7. Your Regional Privacy Rights

Depending on where you live, you may have the following rights:

- **Philippines (Data Privacy Act of 2012 — R.A. 10173):** Right to be informed, right to object, right to access, right to rectification, right to erasure or blocking (subject to ledger conservation), right to damages, right to data portability, and right to file a complaint with the **National Privacy Commission (NPC)**.
- **European Union / EEA & United Kingdom (GDPR / UK GDPR):** Right to access, rectify, erase (subject to ledger conservation), restrict, or object to processing; right to data portability; right to withdraw consent; and right to lodge a complaint with your local supervisory authority (e.g., an EU DPA or the UK **ICO**). We notify relevant authorities of qualifying data breaches within **72 hours**.
- **United States — California (CCPA / CPRA) & Other State Privacy Laws (including Virginia VCDPA, Colorado CPA, Connecticut CTDPA, Utah UCPA, Texas TDPSA, and comparable laws):** Right to know/access what personal information is collected, right to delete, right to correct, right to data portability, right to appeal a denied rights request, and right to non-discrimination. **We do not "sell" or "share" personal information** for cross-context behavioral advertising, and we do not engage in targeted advertising or profiling in furtherance of legal/similarly significant decisions.
- **United States — COPPA:** Online accounts for children under 13 are disabled in v1. If a child under 13 has inadvertently created an account, a parent or legal guardian may contact us to review and delete that account immediately.
- **Brazil (LGPD — Law No. 13.709/2018):** Right to confirm processing, access, correct, anonymize/block/delete unnecessary or non-compliant data, port data, revoke consent, and petition the **ANPD** (*Autoridade Nacional de Proteção de Dados*).
- **Canada (PIPEDA & Provincial Privacy Laws):** Right to access personal information, challenge its accuracy, withdraw consent, and file a complaint with the **Office of the Privacy Commissioner of Canada (OPC)** or applicable provincial commissioner.
- **Australia (Privacy Act 1988 & Australian Privacy Principles):** Right to access and request correction of personal information held about you and to complain to the **Office of the Australian Information Commissioner (OAIC)**.
- **Japan (APPI) & South Korea (PIPA):** Right to request disclosure, correction, addition, deletion, or suspension of use/third-party provision of personal data, and to withdraw consent.
- **Southeast Asia & Asia-Pacific (e.g., Singapore PDPA, Malaysia PDPA, Indonesia PDP Law No. 27/2022, Thailand PDPA, and comparable laws):** Right to access and correct your personal data, withdraw consent, and contact your local data protection authority where applicable.
- **People's Republic of China (PIPL):** Right to know, decide, access, copy, correct, supplement, and delete personal information, and to withdraw separate consent.

To exercise any of these rights, contact `privacy@pokox.dpdns.org`. We will verify your identity and respond within the statutory timeframe (typically 30–45 days).

---

## 8. Security & Incident Response

We protect data using TLS encryption in transit, OS keystore token storage, hardware-key elevation for moderators, and role-scoped access controls. In the event of a personal data breach, we follow our incident response runbook with a **72-hour** regulatory notification clock where required.

---

## 9. Changes to This Policy

We will post updates to this Privacy Policy with a revised "Last Updated" date and notify users of material changes before they take effect.
