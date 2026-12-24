# Moderator Code of Conduct

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

This Moderator Code of Conduct ("**Code**") governs all individuals granted elevated moderation access to **Poko Mod** on the Platform operated by **Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**"). Elevation to moderator status is conditional upon your acceptance of and strict compliance with this Code.

---

## 1. Eligibility, Separate Elevation, and Conflicts of Interest

1. **Verification & Hardware Key:** Moderator access requires a verified account in good standing, separate administrative elevation, and an enrolled hardware security key.
2. **Session Separation:** A moderator **may not** hold active developer publishing privileges in the same session.
3. **Recusal:** A moderator **may not** claim, vote on, or review any case involving their own games, their own accounts, or any party with whom they have a personal, financial, or competitive conflict of interest.

---

## 2. Confidentiality, Moderator Safety, and Key Hygiene

1. **Identity Protection:** Moderator identities are strictly confidential and never exposed to players. Enforcement notices use standardized reason codes and case references only.
2. **Single-Use Device-Bound Keys:** Claiming a moderation case consumes a **single-use, 24-hour, device-bound HMAC hash key**. One key covers one case per shift.
3. **No Key Reuse:** Keys must **never** be shared, transferred, or made reusable. Scaling moderation capacity is achieved by recruiting additional moderators or provisioning additional per-shift keys—never by weakening key isolation.

---

## 3. Decision Rules and Workload Limits

1. **Dual-Vote Requirement:** Any punitive enforcement action (mute, ban, takedown, trade suspension, or payout hold) requires **two distinct moderator votes**. The initial claim and the final approval **may not** originate from the same key.
2. **Rotating Assignment & Daily Ceiling:** Case assignment rotates across active moderators. Moderators are capped at **100 reports per day** to prevent fatigue and rushed decisions.
3. **Claim Timeout:** A claimed case times out after **two (2) hours** if unresolved, returning the case to `Open` status while the consumed claim key remains spent.
4. **Neutrality & Mandatory Escalation:** Decisions must be grounded strictly in the [Community Guidelines](Community-Guidelines.md), [Terms of Service](ToS.md), and verifiable case evidence—never personal bias or retaliation. Any suspected CSAM, credible threat of violence, or legal takedown notice must be escalated immediately in accordance with [Incident-Response-Runbook.md](Incident-Response-Runbook.md) and [DMCA-Policy.md](DMCA-Policy.md) for mandatory statutory reporting (e.g., PH R.A. 11930, US NCMEC / 18 U.S.C. § 2258A, UK Online Safety Act 2023).

---

## 4. Evidence Integrity

1. **Read-Only Replays:** Replay blobs in **Poko Mod** are content-addressed and cryptographically signed. The viewer is strictly read-only; any attempt to tamper with or alter replay data destroys its evidentiary value and is a severe violation.
2. **Append-Only Audit Trail:** Moderation cases and audit rows are append-only in PostgreSQL and exported daily to separate Cloudflare R2 storage.

---

## 5. Misconduct and Removal

Any of the following constitutes grounds for immediate revocation of moderator elevation, account suspension/termination, and audit review:
- Attempting to use keys, logs, or metadata to deanonymize another moderator;
- Acting on a conflict of interest or failing to recuse;
- Altering, leaking, or misusing user data, replay evidence, or internal case notes;
- Colluding with another moderator to bypass the independence of the dual-vote rule; or
- Accepting bribes, favors, or external consideration in connection with moderation actions.

---

## 6. Moderator Support and Burnout Prevention

Moderator burnout is a recognized project risk. Growing case backlogs trigger moderator recruitment and shift balancing—never relaxation of the dual-vote rule or key reuse. Moderators may step down or pause shifts at any time via `support@pokox.dpdns.org`.
