> **PRE-LAUNCH (NOT FINAL) (LEG-04).** Not legal advice. Register a designated DMCA agent before public launch. See [`docs/plan/20-legal-privacy.md`](../plan/20-legal-privacy.md) and [`docs/plan/08-publishing-and-versions.md`](../plan/08-publishing-and-versions.md).

# DMCA Copyright Policy

**Effective Date:** `2026-12-02 (Pre-Launch)`  
**Last Updated:** `2026-12-02`  
**Version:** `0.1-pre-launch (Not Final)`

**Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**") respects the intellectual property rights of creators and expects all users and developers to do the same. We respond expeditiously to valid notices of alleged copyright infringement in accordance with the U.S. Digital Millennium Copyright Act (17 U.S.C. § 512) ("**DMCA**") and comparable applicable laws.

---

## 1. Designated DMCA Agent

A designated DMCA agent must be registered with the U.S. Copyright Office prior to public launch (`LEG-04`). Contact details will also be published in `/.well-known/security.txt` and the footer of every Platform application:

- **Designated Agent:** `PokoX Copyright Agent`
- **Project:** Project Poko
- **Email:** `pokox.commercial@gmail.com`

---

## 2. Submitting a Takedown Notice

If you believe content hosted on PokoX infringes your copyright, send a written notice to our Designated Agent containing **all** of the following elements required under 17 U.S.C. § 512(c)(3):

1. A physical or electronic signature of the copyright owner or a person authorized to act on their behalf;
2. Identification of the copyrighted work claimed to have been infringed (or a representative list if multiple works are covered);
3. Identification of the allegedly infringing material and information reasonably sufficient to locate it on the Platform (specifically: **game ID, word registry slug, or asset Content ID (`CID`)**);
4. Your contact information (name, mailing address, telephone number, and email address);
5. A statement that you have a **good-faith belief** that use of the material in the manner complained of is not authorized by the copyright owner, its agent, or the law; and
6. A statement that the information in the notice is accurate, and **under penalty of perjury**, that you are the copyright owner or authorized to act on behalf of the owner.

*Misrepresentation Warning:* Under 17 U.S.C. § 512(f), any person who knowingly materially misrepresents that material is infringing may be liable for damages.

---

## 3. Takedown Action and Ledger Preservation

Upon receipt of a valid, complete DMCA notice:

1. **Atomic Takedown:** The live release pointer is moved in a single atomic transaction, and the affected release or asset is marked **taken down**;
2. **Audit & Cache Invalidation:** An append-only audit event is written and edge/CDN caches are invalidated;
3. **Notification:** We promptly notify the affected developer of the takedown and provide a copy of the notice (redacting personal contact details only where required); and
4. **Shareholder Refunds:** If a taken-down game was listed on the Exchange, shareholders are refunded in Pokoins in accordance with the [Marketplace and Exchange Terms](Marketplace-and-Exchange-Terms.md) while preserving double-entry ledger conservation.

---

## 4. Submitting a Counter-Notice

If you believe your content was removed or disabled by mistake or misidentification, you may submit a written counter-notice to our Designated Agent containing:

1. Your physical or electronic signature;
2. Identification of the material that was removed and its prior location (**game ID, word registry slug, or asset `CID`**);
3. A statement **under penalty of perjury** that you have a good-faith belief the material was removed or disabled as a result of mistake or misidentification;
4. Your name, mailing address, and telephone number; and
5. A statement that you consent to the jurisdiction of the Federal District Court for the judicial district in which your address is located (or any federal judicial district in which Project Poko may be found if outside the United States), and that you will accept service of process from the person who provided the original takedown notice or their agent.

Upon receipt of a valid counter-notice, we will forward it to the original complainant. Unless the complainant notifies us within **10–14 business days** that they have filed a court action seeking a court order to restrain you from engaging in infringing activity, we may restore the removed material.

---

## 5. Repeat Infringer Policy

In accordance with the DMCA and our [Terms of Service](ToS.md), Project Poko will terminate, in appropriate circumstances, the accounts of users and developers who are repeat infringers. Policy updates are tracked in a public changelog (`CHANGELOG.md`).
