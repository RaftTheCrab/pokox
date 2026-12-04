# Incident Response Runbook (LEG-05 & LEG-06)

**Last Updated:** `2026-12-04`  
**Version:** `1.1`  
**Primary Contact:** `security@pokox.dpdns.org`

This runbook defines Project Poko's response procedure for security and personal-data incidents, including multi-jurisdiction regulatory notification clocks and backup-restore verification (`LEG-06`).

---

## 1. Severity Classification

| Severity | Examples | Response Target |
|---|---|---|
| **SEV-1 (Critical)** | Confirmed breach of PII (Firebase/PostgreSQL), compromised signing keys, ledger manipulation, CSAM incident | Immediate (< 1 hour) |
| **SEV-2 (High)** | Vulnerability in authority validator or `.pkB` enforcement, unauthorized moderator key use, vendor breach notice | < 4 hours |
| **SEV-3 (Medium)** | Non-PII service outage, isolated abuse/DoS, single-account compromise | < 24 hours |

---

## 2. Response Timeline

1. **T + 0h — Triage & Containment:**
   - Confirm scope, affected stores (see [Data-Map.md](Data-Map.md)), and whether personal data is involved.
   - Rotate compromised tokens/keys, revoke affected moderator/developer/node keys, and preserve logs/audit rows (do not overwrite PostgreSQL audit logs or R2 daily exports).
2. **T + 24h — Impact Assessment:**
   - Identify affected data categories, approximate user count, affected jurisdictions, and whether data was encrypted/hashed (e.g., OS keystore tokens, hashed ledger IDs).
   - Coordinate with affected sub-processors ([Vendor-DPA-Checklist.md](Vendor-DPA-Checklist.md)).
3. **T + 72h & Statutory Notification Clocks:**
   - Trigger regulatory and user notifications according to the strictest applicable deadline (see Section 3).
4. **Post-Incident — Review & Remediation:**
   - Document root cause, timeline, and preventive controls; update [SECURITY.md](../../SECURITY.md) / advisories and [Transparency-Report-Template.md](Transparency-Report-Template.md) metrics if applicable.

---

## 3. Global Breach Notification Clocks

| Jurisdiction / Law | Regulator | Trigger & Statutory Deadline |
|---|---|---|
| **Philippines (R.A. 10173 / NPC Circular 16-03)** | National Privacy Commission (**NPC**) | **72 hours** from knowledge/reasonable belief of a qualifying personal data breach; notify affected data subjects within **72 hours** |
| **EU / EEA (GDPR Art. 33–34)** | Lead EU Supervisory Authority (DPA) | **72 hours** of awareness unless unlikely to result in risk to rights/freedoms; notify users without undue delay if high risk |
| **United Kingdom (UK GDPR)** | Information Commissioner's Office (**ICO**) | **72 hours** of awareness; notify users without undue delay if high risk |
| **Singapore (PDPA)** | Personal Data Protection Commission (**PDPC**) | As soon as practicable, and no later than **3 calendar days** after assessing the breach is notifiable |
| **Brazil (LGPD Art. 48)** | **ANPD** & Data Subjects | **3 business days** (ANPD Resolution CD/ANPD No. 15/2024) from awareness of relevant risk/damage |
| **Australia (Privacy Act 1988 — NDB)** | **OAIC** & Affected Individuals | As soon as practicable after forming reasonable grounds to believe an eligible data breach occurred (30-day assessment max) |
| **United States (State Breach Laws)** | State Attorneys General & Residents | Without unreasonable delay (typically **30–45 days** depending on state law, e.g., CA, TX, NY, FL) |
| **Japan (APPI) & South Korea (PIPA)** | **PPC** (Japan) / **PIPC** (Korea) | Prompt preliminary report (typically **3–5 days** in Japan; **72 hours** in South Korea) + follow-up report |
| **CSAM / Child Exploitation (Mandatory)** | **PH Authorities (R.A. 11930)** / **NCMEC (18 U.S.C. § 2258A)** / Local Law Enforcement | **Immediate** preservation and mandatory statutory reporting upon discovery |

---

## 4. Backup Restore Drill (`LEG-06`)

To ensure ledger conservation and audit continuity:
1. Run periodic restore drills of PostgreSQL (identity, ledger, cases, audit) and Cloudflare R2 daily audit exports into an isolated staging environment.
2. Verify double-entry ledger balance conservation (`SUM(debits) == SUM(credits)`), replay integrity, and the **30-day PII scrub + hashed `userId`** job.
3. Record drill date, RPO/RTO achieved, and operator sign-off in the engineering log.

---

## 5. Contacts

- **Security Incidents:** `security@pokox.dpdns.org`
- **Privacy Incidents & Data Protection:** `privacy@pokox.dpdns.org`
- **Public Vulnerability Disclosure:** [SECURITY.md](../../SECURITY.md) and [`/.well-known/security.txt`](../../.well-known/security.txt)
- **Copyright / Takedown:** `dmca@pokox.dpdns.org` ([DMCA-Policy.md](DMCA-Policy.md))

### 5.1 Escalation order

| Order | Role | Mailbox | Decides |
|---|---|---|---|
| 1 | Incident lead | `security@pokox.dpdns.org` | Severity, containment, who is told |
| 2 | Privacy owner | `privacy@pokox.dpdns.org` | Whether personal data is involved, regulator and user notices |
| 3 | Copyright owner | `dmca@pokox.dpdns.org` | Takedown and rights incidents |
| 4 | Maintainer of record | repository owner account | Public statement, transparency report entry, post-mortem sign-off |

Rules:

- The mailbox is the handoff. A call or a chat message is not a record: whoever learns of an incident opens a thread on the mailbox of the role that owns it, inside the response target in Section 1.
- **SEV-1:** incident lead acknowledges in under one hour and brings the privacy owner in at once. No public statement before maintainer sign-off.
- **SEV-2:** acknowledge in under four hours; the privacy owner joins whenever personal data may be involved.
- **SEV-3:** acknowledge within 24 hours.
- **CSAM or child exploitation:** no severity debate. Preserve, contain and report under Section 3 immediately, then record.
- If the incident lead cannot be reached inside the target, the privacy owner acts as lead; if both are unreachable, the maintainer of record acts. One person holding several roles follows the same order and still writes to each mailbox, so the record shows every decision and who made it.
- Containment of credentials and endpoints is manual rotation today: revoke the key, rotate the signing key, take the endpoint down. The kill switch for `IDN-07` exists as a module (`poko/api/admin/kill_switch.hpp`, with a passing acceptance test) but is not wired to an endpoint yet; until it is, these manual steps are the only containment path, and an incident that needed the kill switch is itself a severity escalation.

---

## 6. Notification templates

Every template marks fields to fill as `[square brackets]`. A notice is not sent with a bracket still in it. These are outlines, not legal advice: the privacy owner checks the final text against the applicable clock in Section 3 and against any counsel comment recorded in [README.md](README.md).

### 6.1 User notice (email or in-app)

Subject: `Important security notice about your Project Poko account`

- **What happened:** `[one sentence, plain language]`
- **When:** `[date and time window, UTC]`
- **What information was involved:** `[categories from Data-Map.md]`
- **What we have done:** `[containment and fixes]`
- **What you can do:** `[credential reset, what to watch for]`
- **Contact:** `privacy@pokox.dpdns.org`
- `[Do not include affected-user counts, another user's data, or speculation about the attacker.]`

### 6.2 Regulator notice (NPC, and the equivalent fields for a DPA or the ICO)

Personal data breach notification under R.A. 10173 and NPC Circular 16-03.

- **Notifying entity and contact:** `[entity, address, privacy@pokox.dpdns.org]`
- **Discovery:** `[date and time of awareness, UTC]`; breach itself `[date and time, if different]`
- **Nature of the breach:** `[unauthorized access, loss or alteration; how it happened]`
- **Personal data and data subjects:** `[categories, approximate number]`
- **Likely consequences:** `[realistic description]`
- **Measures taken:** `[containment, remediation, measures against recurrence]`
- **Data subjects already notified:** `[yes or no, when, by which template]`
- `[Attach the incident record from 6.3.]`

### 6.3 Incident record (internal, one per incident)

- **ID and opened at:** `[INC-YYYYMMDD-nn, UTC]`
- **Severity and reporter:** `[SEV-n, role and mailbox]`
- **Stores affected:** `[tables and tools from Data-Map.md]`
- **Data categories and counts:** `[what was exposed, approximate scale]`
- **Timeline of decisions:** `[time, decision, who made it]`
- **Notifications sent:** `[recipient class, time, channel, template version]`
- **Containment actions:** `[keys revoked, endpoints down, patches shipped]`
- **Root cause and preventive actions:** `[cause, owner, due date]`

Records are kept with the engineering log named in Section 4 and feed the metrics in [Transparency-Report-Template.md](Transparency-Report-Template.md).
