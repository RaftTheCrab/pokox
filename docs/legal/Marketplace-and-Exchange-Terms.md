> **v1 Status:** The **PokoX Exchange** (game support shares, bonding curve, and dividends) is **disabled in v1** and will remain disabled until separately announced and enabled.

# Marketplace and Exchange Terms

**Effective Date:** `2026-12-03`  
**Last Updated:** `2026-12-03`  
**Version:** `1.0`

These Marketplace and Exchange Terms ("**Marketplace Terms**") govern your participation in the **PokoX Marketplace** (virtual asset listings) and the **PokoX Exchange** (virtual game support shares) operated by **Project Poko** ("**PokoX**", "**we**", "**us**", or "**our**"). These Marketplace Terms supplement the [Terms of Service](ToS.md) and [Virtual Currency and Refund Terms](Virtual-Currency-and-Refund-Terms.md).

---

## 1. Nature of Game Support Shares (Not Securities)

1. **Terminology and Intent.** The Exchange allows eligible adult users to **support a game** using virtual Pokoins—never to "invest."
2. **Virtual Support Units Only.** Game shares are virtual, non-monetary support units usable solely within PokoX. They are **not** financial securities, equity, debt, derivatives, commodities, or investment contracts, and they carry **no promise or expectation of financial return**.
3. **No Real-Money Buy-In or Cash-Out (Global Regulatory Boundary).** Shares cannot be purchased with real-world currency, cannot be redeemed for real-world currency, and cannot be transferred outside PokoX. All dividends are paid exclusively in virtual Pokoins redeemable only inside PokoX. Accordingly, shares are designed as closed-loop virtual units—not regulated securities, crypto-assets, e-money, or investment instruments under Philippine (SEC/BSP), U.S. (SEC/FinCEN), EU (MiCA/MiFID II/PSD2), UK (FCA), Singapore (MAS), or comparable regional laws. If any jurisdiction restricts virtual game-support features, access may be geo-restricted as required by law.

---

## 2. Eligibility and Access Gates

1. **User Age Gate (18+):** Access to the Exchange is strictly restricted to verified accounts aged **18 or older** (or the age of majority in your jurisdiction, if higher), enforced server-side. Accounts under 18 have **no Exchange access**.
2. **Game Listing Eligibility:** A published game may list on the Exchange only after meeting all of the following thresholds:
   - At least **30 days** since initial public release;
   - At least **500 active users**;
   - At least **1,000 CCU-hours**; and
   - A clean moderation and compliance record.
3. **Prohibited Features:** Leverage, margin trading, short selling, real-money buy-in, and real-money cash-out are strictly prohibited.

---

## 3. Supply, Lock-Ups, and Bonding Curve Pricing

1. **Share Supply:** Each listed game has a fixed supply of **10,000 virtual shares**. The game's developer retains **20% (2,000 shares)**, which are **locked for 180 days** from listing.
2. **Bonding Curve (v1):** Version 1 of the Exchange operates exclusively via an automated bonding curve:
   `P(s) = 2 * (1 + s / 4000)^2` Pokoins
   *(An order-book v2 will not be enabled without prior manipulation-monitoring data.)*

---

## 4. Taxes, Dividends, Position Caps, and Circuit Breakers

1. **Seller-Side Tax Pool:** A **15% seller-side tax** applies to asset sales and share trades for a listed game and flows into that game's dividend pool.
2. **Weekly Dividends:** Weekly dividends are distributed pro rata from that game's tax pool using exact integer floor math.
3. **Position Caps:** To prevent concentration and manipulation, each user is subject to:
   - Maximum **5%** of any single game's shares;
   - Maximum **20** games held concurrently; and
   - Maximum **10,000 Pokoins** exposure per game.
4. **Holding Lock-Ups:** User-acquired shares are subject to a **7-day lock-up**; developer-retained shares are subject to a **180-day lock-up**.
5. **Circuit Breaker:** Secondary trades are subject to a **±10% per 24-hour** price-movement circuit breaker.

---

## 5. Shareholder Perks

Holding shares may unlock non-monetary, cosmetic, or advisory perks at the following thresholds:
- **10 shares:** Supporter badge
- **100 shares:** Cosmetic item
- **500 shares:** Profile title
- **1,000 shares:** Access to shareholder server
- **2,500 shares:** Quarterly advisory vote

Perks are strictly cosmetic or advisory; they **never** alter ledger balances, moderation decisions, bans, or software releases.

---

## 6. Market Misconduct and Delisting Refunds

1. **Prohibited Manipulation:** Wash trading, self-trading, coordinated spoofing, or Sybil manipulation creates a review case in **Poko Mod**. Confirmed misconduct may result in trade suspension, permanent ban, and reversal of manipulative trades as new balanced ledger transactions.
2. **Delisting Refunds:** If a listed game remains offline for **90 consecutive days** or is taken down, the game is delisted and shareholders are refunded the **last price minus 15%** in Pokoins via balanced ledger transactions.

---

## 7. Ledger Conservation

Pokoins and share ledgers move atomically. Orphan transactions are impossible by design, and client-reported share counts are never trusted.
