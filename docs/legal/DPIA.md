# Data Protection Impact Assessment (DPIA)

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`  
**Owner:** `Project Poko Engineering`  
**Contact:** `privacy@pokox.dpdns.org`

---

## 1. Purpose and Scope

This DPIA evaluates privacy risks across **PokoX**, **Poko Studio**, **Poko Mod**, and the Platform backend, covering:
- Account identity and authentication (Firebase Auth + PostgreSQL);
- Server-side age-tier enforcement (13+ online accounts in v1; under-13 limited to offline Guest Mode; Exchange disabled in v1);
- Anti-fraud device fingerprinting and moderation case/replay systems; and
- Pseudonymized permanent double-entry ledger retention.

---

## 2. Necessity and Proportionality

Project Poko is a $0 non-profit platform with **zero ad tracking** and **zero data sales**. Data collection is minimized to what is strictly necessary for account security, deterministic multiplayer, moderation safety, and ledger conservation (see [Data-Map.md](Data-Map.md)).

---

## 3. Identified Risks and Architectural Mitigations

| Risk | Severity (Pre-Mitigation) | Mitigation Already Built Into Architecture | Residual Risk |
|---|---|---|---|
| **Unauthorized token/credential theft** | High | Refresh tokens stored only in OS keystore (Windows Credential Manager / Android Keystore); never logged | Low |
| **Exposure of minor data / profiling** | High | Server-side age gates; telemetry disabled for minors & guests; no chat/Exchange for under-13; no ad SDKs | Low |
| **Re-identification from replay rings** | Medium | Replay rings expire after 30 days (unless locked as case evidence) and exclude inventory & economy fields | Low |
| **Moderator harassment / doxxing** | High | Moderator identities hidden; single-use 24h device-bound HMAC keys; notices use reason codes only | Low |
| **Account deletion vs. ledger integrity** | Medium | PII scrubbed 30 days after deletion; ledger rows retained under a one-way hashed `userId` (disclosed in Privacy Policy) | Low–Medium |
| **Third-party sub-processors & cross-border transfers** | Medium | Service inventory, DPA statuses, and SCCs/UK IDTA/DPF/LGPD/PIPL safeguards tracked in [Vendor-DPA-Checklist.md](Vendor-DPA-Checklist.md); minimal PII shared | Low–Medium |
| **Higher regional digital-consent ages (EU 13–16, Korea/PRC 14)** | Medium | Server-side age tier enforcement; under-13 online accounts disabled in v1; parental-consent & regional gate checks before enabling higher-threshold online features | Low |
| **CSAM / harmful UGC exposure** | High | Zero-tolerance ban, dual-vote moderation, immediate removal, and mandatory statutory reporting (PH R.A. 11930, US 18 U.S.C. § 2258A / NCMEC, UK OSA 2023) | Low–Medium |

---

## 4. Ongoing Operational Controls

1. Keep the third-party service inventory in [Vendor-DPA-Checklist.md](Vendor-DPA-Checklist.md) (`LEG-02`) updated whenever services change.
2. Keep under-13 online accounts and the Exchange disabled until verifiable parental consent and compliance checks are explicitly enabled.
3. Run periodic backup-restore drills (`LEG-06`) and verify the 30-day PII scrub + hashed-ID ledger job.
