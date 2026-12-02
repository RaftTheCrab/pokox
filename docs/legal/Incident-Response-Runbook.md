> **PRE-LAUNCH (NOT FINAL) (LEG-05).** See [`docs/plan/20-legal-privacy.md`](../plan/20-legal-privacy.md) and [`Privacy-Policy.md`](Privacy-Policy.md).

# Incident Response Runbook (LEG-05)

**Last Updated:** `2026-12-02`  
**Version:** `0.1-pre-launch (Not Final)`  
**Primary Contact:** `pokox.commercial@gmail.com`

This runbook defines Project Poko's response procedure for security and personal-data incidents, including the **72-hour** regulatory notification clock required under GDPR / UK GDPR.

---

## 1. Severity Classification

| Severity | Examples | Response Target |
|---|---|---|
| **SEV-1 (Critical)** | Confirmed breach of PII (Firebase/PostgreSQL), compromised signing keys, ledger manipulation, CSAM incident | Immediate (< 1 hour) |
| **SEV-2 (High)** | Vulnerability in authority validator or `.pkB` enforcement, unauthorized moderator key use, vendor breach notice | < 4 hours |
| **SEV-3 (Medium)** | Non-PII service outage, isolated abuse/DoS, single-account compromise | < 24 hours |

---

## 2. Response Timeline (72-Hour Clock)

1. **T + 0h — Triage & Containment:**
   - Confirm scope, affected stores (see [Data-Map.md](Data-Map.md)), and whether personal data is involved.
   - Rotate compromised tokens/keys, revoke affected moderator/developer keys, and preserve logs/audit rows (do not overwrite PostgreSQL audit logs or R2 daily exports).
2. **T + 24h — Impact Assessment:**
   - Identify affected data categories, approximate user count, and whether data was encrypted/hashed (e.g., OS keystore tokens, hashed ledger IDs).
   - Coordinate with affected sub-processors ([Vendor-DPA-Checklist.md](Vendor-DPA-Checklist.md)).
3. **T + 72h — Regulatory & User Notification (if required):**
   - If the incident poses a risk to individuals' rights and freedoms under GDPR / UK GDPR, notify the relevant supervisory authority within **72 hours** of awareness.
   - If the incident poses a high risk to affected users, notify affected users without undue delay via email or in-app notice.
4. **Post-Incident — Review & Remediation:**
   - Document root cause, timeline, and preventive controls; update [SECURITY.md](../../SECURITY.md) / advisories if applicable.

---

## 3. Contacts

- **Security & Privacy Incidents:** `pokox.commercial@gmail.com`
- **Public Vulnerability Disclosure:** [SECURITY.md](../../SECURITY.md) and [`/.well-known/security.txt`](../../.well-known/security.txt)
- **Copyright / DMCA:** `pokox.commercial@gmail.com` ([DMCA-Policy.md](DMCA-Policy.md))
