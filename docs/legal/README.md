# Project Poko Legal, Privacy & Compliance Suite

> **Decision (2026-12-04):** The suite is complete as drafted and is relied on as written. The operator lives in the **Republic of the Philippines**, which these documents declare as the primary governing law ([ToS.md](ToS.md) § 11); the mandatory laws of a user's own country stay in force where they cannot be waived. Review by qualified legal counsel was **not obtained**, because it costs money the project does not have, so every document carries that limitation and nothing here is legal advice. Reversing the decision means commissioning review document by document and recording it in this file.

---

## 1. Document Index

### Core User & Platform Agreements
- [Terms of Service](ToS.md) — Core platform terms, intermediary safe harbors (PH R.A. 8792 § 30, US 47 U.S.C. § 230, EU DSA, Brazil Marco Civil), no "safe space" / non-child-directed disclaimers, and regional consumer law carve-outs.
- [End User License Agreement (EULA)](EULA.md) — Client/Studio/Mod software license, open-source component notices, and statutory interoperability carve-outs.
- [Community Guidelines](Community-Guidelines.md) — Behavioral standards, anti-RMT/Sybil rules, dual-vote moderation, mandatory CSAM reporting, and copyright-copying prohibition.

### Privacy & Data Governance
- [Privacy Policy](Privacy-Policy.md) — Data collection, 30-day PII scrub + hashed ledger conservation, privacy-by-design controls, and regional rights (PH DPA/NPC, GDPR/UK GDPR, US CCPA/CPRA & state laws, Brazil LGPD, Canada PIPEDA, Australia Privacy Act, Japan APPI, South Korea PIPA, ASEAN PDPAs, PRC PIPL).
- [Children's Privacy Notice](Childrens-Privacy-Notice.md) — General-audience / non-child-directed positioning, v1 under-13 online account disablement (offline Guest Mode only), and global child-safety frameworks (COPPA, PH R.A. 11930, GDPR Art. 8 / DSA Art. 28, UK AADC / OSA 2023, LGPD Art. 14).
- [Data Map (`LEG-03`)](Data-Map.md) — Canonical inventory of stores, retention, deletion/pseudonymization, and cross-border transfer mechanisms.
- [Data Protection Impact Assessment (DPIA)](DPIA.md) — Risk assessment and architectural mitigations.

### Creators, Economy & IP
- [Developer Agreement](Developer-Agreement.md) — Publishing obligations, originality warranty, external sales rules, sole developer IP accountability, forceful takedowns, and non-involvement in private disputes.
- [Copyright & Takedown Policy](DMCA-Policy.md) — Multi-region notice-and-takedown (PH R.A. 8293 & R.A. 8792 § 30, US DMCA § 512, EU DSA Art. 16–17 & Directive 2019/790, UK CDPA 1988, and global equivalents), forceful removal, and repeat-infringer policy.
- [Virtual Currency and Refund Terms](Virtual-Currency-and-Refund-Terms.md) — Closed-loop zero-cash-value Pokoins rules, authoritative ledger, activity proof, and global non-e-money/non-money-transmission framing.
- [Marketplace and Exchange Terms](Marketplace-and-Exchange-Terms.md) — 18+ Exchange rules (disabled in v1), bonding curve, position caps, delisting refunds, and global non-securities framing.

### Contributors, Donors & Operations
- [Donor Agreement](Donor-Agreement.md) — 18-clause agreement for community-donated compute nodes.
- [Contributor License Agreement (CLA) & DCO](Contributor-CLA.md) — Contributor copyright retention, perpetual license grant, DCO sign-off, and governance boundaries.
- [Moderator Code of Conduct](Moderator-Code-of-Conduct.md) — Dual-vote rule, single-use device-bound HMAC keys, conflict-of-interest recusal, and mandatory escalation.
- [Vendor DPA Checklist (`LEG-02`)](Vendor-DPA-Checklist.md) — Sub-processor inventory, DPA status, and cross-border transfer mechanisms.
- [Incident Response Runbook (`LEG-05` & `LEG-06`)](Incident-Response-Runbook.md) — Severity tiers, global breach notification clocks, and backup-restore drill procedure.
- [Transparency Report Template](Transparency-Report-Template.md) — Periodic public reporting template for takedowns, moderation, law-enforcement requests, DSRs, and breaches.

---

## 2. Pre-Launch Gate Tracker (`docs/plan/20-legal-privacy.md`)

| Gate | Requirement | Current Status |
|---|---|---|
| **LEG-01** | All legal & policy drafts exist and are marked for counsel review | `Drafted (17 documents in docs/legal/) — Counsel Not Obtained by Decision (PH law declared)` |
| **LEG-02** | Every sub-processor vendor has a tracked DPA & transfer status | `Accepted in Vendor-DPA-Checklist.md — Standard Terms, Not Counsel-Verified` |
| **LEG-03** | Data map published | `Drafted in Data-Map.md` |
| **LEG-04** | Copyright / DMCA takedown contact & pipeline | `Gate in dmca_agent.py (fail-closed) — Not Registered by Decision` |
| **LEG-05** | Incident response runbook & contacts | `Templates & escalation chain in Incident-Response-Runbook.md § 5-6 — Kill-Switch Hookup Pending IDN-07` |
| **LEG-06** | Backup restore drill | `Procedure Documented — Execution Pending` |
| **LEG-07** | `SECURITY.md` and `/.well-known/security.txt` | `Present in Repo` |
