> **PRE-LAUNCH (NOT FINAL).** See [`docs/plan/20-legal-privacy.md`](../plan/20-legal-privacy.md), [`Privacy-Policy.md`](Privacy-Policy.md), and [`Data-Map.md`](Data-Map.md).

# Data Protection Impact Assessment (DPIA)

**Last Updated:** `2026-12-02`  
**Version:** `0.1-pre-launch (Not Final)`  
**Owner:** `Project Poko Engineering`  
**Contact:** `pokox.commercial@gmail.com`

---

## 1. Purpose and Scope

This DPIA evaluates privacy risks across **PokoX**, **Poko Studio**, **Poko Mod**, and the Platform backend before public launch, covering:
- Account identity and authentication (Firebase Auth + PostgreSQL);
- Age-tier enforcement (under-13 COPPA consent, 13–17 restrictions, 18+ Exchange gate);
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
| **Third-party sub-processors** | Medium | Service inventory documented in [Vendor-DPA-Checklist.md](Vendor-DPA-Checklist.md); minimal PII shared | Low–Medium |

---

## 4. Pre-Launch Action Items

1. Review the third-party service inventory in [Vendor-DPA-Checklist.md](Vendor-DPA-Checklist.md) (`LEG-02`).
2. Verify COPPA parental consent workflow before enabling under-13 online accounts.
3. Run a backup-restore drill (`LEG-06`) and verify the 30-day PII scrub + hashed-ID ledger job.
