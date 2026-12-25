# Virtual Currency and Refund Terms

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

These Virtual Currency and Refund Terms ("**Currency Terms**") govern your acquisition, holding, and use of **Pokoins** and other virtual units within the Platform operated by **Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**"). These Currency Terms are incorporated into the [Terms of Service](ToS.md).

---

## 1. Nature of Pokoins (Zero Cash Value)

1. **Virtual Units Only.** Pokoins are non-monetary, virtual accounting units licensed for use solely within PokoX.
2. **No Cash Value & No Purchase/Cash-Out.** Pokoins have **zero cash value**, cannot be purchased with real-world money, cannot be sold or redeemed for real-world money or property, and are strictly **non-transferable** outside PokoX.
3. **Separate Sub-Game Units.** Sub-games such as *Poko Bakery* may use local units (e.g., *Buns*), which exist solely inside that experience and **never** convert into Pokoins.
4. **No Property Interest & Global Non-Money Status.** You have no property, ownership, or monetary interest in Pokoins; Pokoins represent a revocable, limited license to use virtual features inside the Platform. Because Pokoins are closed-loop virtual units with zero cash value and no purchase or cash-out mechanism, they are not legal tender, electronic money, payment instruments, or virtual financial assets under Philippine (BSP), U.S. (FinCEN), EU (PSD2/MiCA), UK (FCA), Singapore (MAS), or comparable regional laws.

---

## 2. Authoritative Double-Entry Ledger

1. **Source of Truth.** The server-side double-entry ledger in PostgreSQL is the sole authoritative record of all Pokoins balances and transactions. Materialized balances are rebuildable caches only.
2. **No Restoration Outside Reversals.** Lost, expired, or client-reported balances are **not** restored except through the published balanced reversal process in Section 6.
3. **Account Deletion.** Upon account deletion, your PII is scrubbed after 30 days, while historical ledger entries are retained permanently under a one-way **hashed user ID** to preserve mathematical ledger conservation.

---

## 3. Supply Cap, Grants, and Play Payouts

1. **Total Supply Cap.** Total Pokoins supply is capped at **100,000,000 Pokoins**.
2. **Weekly Grants.** Eligible accounts receive a weekly grant of **`1,500 × R` Pokoins** per week, where `R` is a global rate clamped between `0.5` and `1.5` and published every Monday alongside all calculation inputs. Child accounts (under 13) are subject to capped grants.
3. **Active Play Payouts.** Verified active play earns **5 Pokoins per 2-minute bucket**, credited in full to the game's developer.

---

## 4. Activity Proof & Anti-Farming Rules

1. **Challenge Mechanism.** A 16-byte activity challenge is issued every **30 seconds**; at least **3 of 4** challenges must pass per 2-minute bucket to qualify for active play payouts.
2. **Clicker / Idle Games.** Clicker games must declare `activityMode: "varied"`. Raw click counts never qualify as valid activity proof.
3. **Zero Payout for Bots/Idle.** Stationary, AFK, automated, or bot-driven sessions earn zero Pokoins and may trigger a moderation review case.

---

## 5. Transfers, Holds, and Transaction Limits

1. **No Peer-to-Peer Transfers.** Direct player-to-player transfers of Pokoins are prohibited and technically disabled.
2. **Transaction Holds & Velocity Limits.** Applicable transactions are subject to a **7-day hold**, and accounts are limited to a maximum of **1,000 transactions per user per day**.
3. **Sinks and Taxes.** Platform sinks and non-pool taxes flow to the designated void account.

---

## 6. Reversals and Refunds

1. **No Cash Refunds.** Because PokoX charges $0 and never sells Pokoins for real money, no real-money refunds exist.
2. **Pokoins Reversal Events.** Pokoins refunds/reversals occur **only** under published rules for:
   - Game takedowns (including DMCA or policy takedowns) with market refunds;
   - Reversed moderation decisions following a successful appeal; or
   - Exchange delisting refunds under the [Marketplace and Exchange Terms](Marketplace-and-Exchange-Terms.md).
3. **Balanced Reversal Accounting.** Every reversal is recorded as a **new balanced double-entry transaction**; historical ledger rows are never mutated or deleted.

---

## 7. Developer Tax Responsibility

Pokoins earned by developers are virtual units; to the extent any jurisdiction treats virtual rewards as taxable, **the developer is solely responsible** for their own tax reporting and obligations. No employment, agency, or payroll relationship is created with Project Poko.

---

## 8. Modification or Discontinuation

We reserve the right to adjust grant formulas, caps, holds, or virtual economy parameters, or to discontinue Pokoins in whole or in part, with prior notice where required by law, without monetary liability to you.
