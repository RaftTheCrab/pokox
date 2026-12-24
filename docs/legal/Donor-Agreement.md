# Community Server Donor Agreement

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

This Community Server Donor Agreement ("**Donor Agreement**") governs voluntary donations of compute hardware and bandwidth ("**Donated Nodes**") to **Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**") for hosting community game sessions. This Agreement supplements our [Terms of Service](ToS.md).

---

## 1. Parties
This Agreement is between you (the "**Donor**") and **Project Poko** (the non-profit project operator maintained in the Republic of the Philippines).

## 2. Voluntary Nature & No Payment
Your donation of server compute and bandwidth is **strictly voluntary**. Project Poko does not receive, buy, lease, or reimburse any money, and does not accept monetary donations. Paying your own hosting, server, or electricity bill is your personal expense and is **not** a PokoX transaction.

## 3. Permitted Use
Donated Nodes may run **only** the official cryptographically signed PokoX validator image and approved multiplayer game sessions for verified developers at no Pokoins cost to developers. Donated Nodes never host PokoX core services.

## 4. Prohibited Access
Donated Nodes operate as **untrusted compute hardware** and have **zero access** to:
- Authoritative PostgreSQL ledgers or Pokoins/share balances;
- User identity, email, phone, or authentication records;
- Moderation cases, replay-ring archives, or audit logs; or
- Other players' or sessions' private data.

## 5. Credentials & Revocation
Each Donated Node receives a scoped node token bound to your verified Donor account (subject to a maximum of **10 nodes per entity**, geo-tagged and capacity-capped). Any misuse, tampering, or unauthorized inspection results in immediate token revocation and permanent removal.

## 6. Donor Operational Obligations
You agree to:
1. Maintain active node heartbeats and apply signed validator image updates promptly;
2. Never inspect, dump, or tamper with in-memory session state; and
3. Report any suspected node compromise, unauthorized root access, or security incident to `security@pokox.dpdns.org` within **one (1) hour** of discovery.

## 7. Withdrawal
You may withdraw a Donated Node at any time by providing **24 hours' notice** to allow graceful session draining, with no penalty.

## 8. Data Handling
Donated Nodes process **in-memory game session state only**, encrypted in transit. All session state is deleted immediately when the session ends.

## 9. No Warranty & No SLA
THE PLATFORM, VALIDATOR IMAGE, AND NODE SCHEDULING ARE PROVIDED **"AS IS"** WITHOUT WARRANTY OR SERVICE-LEVEL AGREEMENT (SLA).

## 10. Limitation of Liability
Project Poko is not liable for game outcomes, player behavior on your node, or any hardware, bandwidth, or hosting damage or overage charges you incur.

## 11. Donor Liability for Misuse
You remain **solely liable** for intentional misuse, denial-of-service, data tampering, or attacks originating from your Donated Node, and you agree to indemnify Project Poko for any third-party claims arising from your misconduct.

## 12. Recognition (No Pokoins)
Recognition is optional (an anonymous mode is available) and consists solely of a **Community Host** badge or public credit—**never Pokoins**, currency, or financial compensation.

## 13. No Influence
Donating compute grants **no** governance voting power, search/ranking boost, moderation immunity, or special developer privileges.

## 14. Termination
Either party may terminate this Donor Agreement upon notice, and Project Poko may terminate immediately upon abuse, security compromise, or breach of these terms.

## 15. Local Law, Permits & Costs
You are solely responsible for complying with all applicable local laws, export/sanctions restrictions, ISP/hosting provider terms of service, data-transfer rules, permits, and power/bandwidth costs in your jurisdiction.

## 16. No Employment or Agency
Nothing in this Agreement creates an employment, agency, partnership, joint venture, or contractor relationship between you and Project Poko.

## 17. Material Changes
Material changes to this Donor Agreement require re-acceptance. Nodes running under superseded terms will be gracefully stopped after **30 days**.

## 18. Survival
Sections 4 (Prohibited Access), 8 (Data Handling), 9 (No Warranty), 10 (Limitation of Liability), 11 (Donor Liability), 15 (Local Law), and 16 (No Employment) survive termination of this Agreement.
