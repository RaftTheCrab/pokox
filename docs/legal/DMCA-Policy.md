# Copyright & Takedown Policy

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

**Project Poko** (operated from the Republic of the Philippines; "**PokoX**", "**we**", "**us**", or "**our**") respects the intellectual property rights of creators worldwide and expects all users and developers to do the same. We act strictly as a neutral technical hosting and distribution platform for user-generated content and respond promptly to valid notices of alleged copyright infringement in accordance with:

- **Philippines:** Intellectual Property Code (**R.A. 8293**) and Electronic Commerce Act (**R.A. 8792, Section 30**);
- **United States:** Digital Millennium Copyright Act (**17 U.S.C. § 512**);
- **European Union / EEA:** **Digital Services Act (Regulation (EU) 2022/2065, Articles 6, 16, and 17)** and **Directive (EU) 2019/790**;
- **United Kingdom:** **Copyright, Designs and Patents Act 1988 (CDPA)**;
- **Other Jurisdictions:** Comparable notice-and-takedown / intermediary safe-harbor laws including Canada (**Copyright Modernization Act**), Australia (**Copyright Act 1968**), Brazil (**Law No. 9.610/1998** & **Marco Civil da Internet**), Japan (**Copyright Act**), South Korea (**Copyright Act**), and Singapore (**Copyright Act 2021**).

> **Intermediary Non-Liability:** Project Poko does not pre-screen, verify, or warrant copyright clearance for developer-submitted games or assets. If a game copies or infringes another game or third-party intellectual property, **the uploading developer—not Project Poko—is solely responsible and legally liable** for that infringement.

---

## 1. Copyright Takedown Contact

Project Poko is a non-profit community project operated from the Philippines and does **not** maintain a U.S. Copyright Office registered DMCA agent, as a recorded decision. Good-faith copyright takedown notices and counter-notices are handled directly by our project maintainers ("**Takedown Contact**") at:

- **Takedown Contact:** `Project Poko Maintainers`
- **Project:** Project Poko
- **Email:** `dmca@pokox.dpdns.org`

Project Poko has **decided not to register a designated agent** with the U.S.
Copyright Office. A designation costs $6 per filing and has to be renewed
every three years, and the project does not collect the money to pay for it.
That decision is recorded in `docs/legal/dmca-agent-registration.json` and
enforced by `backend/workers/publishing/src/dmca_agent.py`: without an active
designation the § 512(c) safe harbor cannot be claimed, so the gate reports
that as a blocker and launch steps do not assume U.S. safe-harbor cover.
Takedowns are still executed in full under this policy — by the Takedown
Contact above, the indemnity in the [Developer Agreement](Developer-Agreement.md),
and the Philippine (R.A. 8293, R.A. 8792 § 30) and EU DSA (Articles 6, 16,
17) intermediary rules listed above.

If the project ever registers, set `status` to `registered` in the same JSON
with the directory number, `registered_at` and `renewal_due_at` (three years
later, renewed by amending or resubmitting), and the gate clears — its tests
already cover that path.

---

## 2. Submitting a Takedown Notice

If you believe content hosted on PokoX infringes your copyright, send a written notice to our Takedown Contact containing **all** of the following elements (modeled on 17 U.S.C. § 512(c)(3) and R.A. 8293):

1. A physical or electronic signature of the copyright owner or a person authorized to act on their behalf;
2. Identification of the copyrighted work claimed to have been infringed (or a representative list if multiple works are covered);
3. Identification of the allegedly infringing material and information reasonably sufficient to locate it on the Platform (specifically: **game ID, word registry slug, or asset Content ID (`CID`)**);
4. Your contact information (name, mailing address, telephone number, and email address);
5. A statement that you have a **good-faith belief** that use of the material in the manner complained of is not authorized by the copyright owner, its agent, or the law; and
6. A statement that the information in the notice is accurate, and **under penalty of perjury**, that you are the copyright owner or authorized to act on behalf of the owner.

*Misrepresentation Warning:* Under 17 U.S.C. § 512(f), any person who knowingly materially misrepresents that material is infringing may be liable for damages.

---

## 3. Forceful Takedown Action, Developer Accountability, and Ledger Preservation

Upon receipt of a valid, complete takedown notice (or upon confirming clear copyright infringement or unauthorized copying in violation of our rules):

1. **Forceful & Immediate Removal:** PokoX will **forcefully and immediately remove** the infringing application, release, or asset without prior notice or liability to the developer. The live release pointer is moved in a single atomic transaction, and the affected release or asset is marked **taken down**;
2. **Audit & Cache Invalidation:** An append-only audit event is written and edge/CDN caches are invalidated;
3. **Developer Sole Accountability & Indemnification:** Under our [Developer Agreement](Developer-Agreement.md) and [Terms of Service](ToS.md), the developer who uploaded the infringing content bears **sole legal and financial responsibility** for any infringement claim and must indemnify, defend, and hold harmless Project Poko from all resulting claims, damages, and expenses. We do not adjudicate private ownership disputes beyond executing rule-based takedowns and counter-notices;
4. **Notification:** We promptly notify the affected developer of the takedown and provide a copy of the notice (redacting personal contact details only where required); and
5. **Shareholder Refunds:** If a taken-down game was listed on the Exchange, shareholders are refunded in Pokoins in accordance with the [Marketplace and Exchange Terms](Marketplace-and-Exchange-Terms.md) while preserving double-entry ledger conservation.

---

## 4. Submitting a Counter-Notice

If you believe your content was removed or disabled by mistake or misidentification, you may submit a written counter-notice to our Takedown Contact containing:

1. Your physical or electronic signature;
2. Identification of the material that was removed and its prior location (**game ID, word registry slug, or asset `CID`**);
3. A statement **under penalty of perjury** that you have a good-faith belief the material was removed or disabled as a result of mistake or misidentification;
4. Your name, mailing address, and telephone number; and
5. A statement that you consent to the jurisdiction of the Federal District Court for the judicial district in which your address is located (or any federal judicial district in which Project Poko may be found if outside the United States) for U.S. DMCA claims—or, for non-U.S. claims, to the competent courts of your jurisdiction or the Republic of the Philippines—and that you will accept service of process from the person who provided the original takedown notice or their agent.

Upon receipt of a valid counter-notice, we will forward it to the original complainant. Unless the complainant notifies us within **10–14 business days** that they have filed a court action seeking a court order to restrain you from engaging in infringing activity, we may restore the removed material (unless restoration is barred by another Platform rule violation).

---

## 5. Repeat Infringer Policy & Transparency

In accordance with **17 U.S.C. § 512(i)**, **R.A. 8293**, **EU DSA Article 23**, and our [Terms of Service](ToS.md), Project Poko will terminate, in appropriate circumstances, the accounts of users and developers who are repeat infringers. Aggregated takedown statistics are published in our periodic transparency reports ([Transparency-Report-Template.md](Transparency-Report-Template.md)), and policy updates are tracked in `CHANGELOG.md`.
