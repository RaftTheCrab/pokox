# 09 — V1.0 Economy, Faucets, Sinks & Exchange

**Goal:** Connect Slice A (*Poko Bakery*) and Slice B (*Poko Playground*) to a tamper-proof, conserved Pokoin economy without inflation or duplication exploits.

## 1. Existing Verified Foundation
- `server/economy/` (`ledger.cpp`, `idempotency.cpp`, `sinks.cpp`, `reversal.cpp`, `shares.cpp`) passes `pokox_economy_ledger_conservation_test` (`G10`), `pokox_economy_trade_trust_test` (`G14`), and `pokox_economy_sim_*` (`SIM-01`–`05`).
- `pokox_client_offline_mode_test` enforces `G9` (offline play grants zero Pokoins).

## 2. V1.0 Integration Plan

### 2.1 Server-Authoritative Faucets & Sinks
- **No client-trusted currency grants:** All Pokoin minting (`weekly_grant`, match completion rewards, Bakery batch payouts) occurs strictly on the authoritative server via `poko::economy::Transaction` with a unique `idem_key` (`session_id:tick:player_id`).
- **Sinks:** Bakery upgrades, cosmetic skins/items, and creator revenue shares (`shares.cpp`) debit balances atomically before granting entitlements.
- **Rate publication (`pokox_economy_rate_publication_test`):** Weekly exchange/sink rates are published deterministically from `sim` metrics (`min_rate >= kRateFloor`, `max_rate <= kRateCeiling`).

### 2.2 Exchange & Trade Trust
- **V1.0 scope:** Keep **order-book v2** deferred (per `old/01-roadmap-and-gates.md` deferred list) and ship only the verified atomic share/Pokoin trade path (`G14`) with trust-tier gating (`G5` step-up required before trading).
- **UI wiring (`client/windows/bridge/poko-shell/src/exchange.rs`, `treasury.rs`):**
  - Bind `TreasuryPanel::sync_from_ledger()` to live server ledger snapshots (showing loading placeholder until synced—never a fake `0`).
  - Bind `ExchangePanel` to live rate publications and atomic trade receipts.

### 2.3 Abuse & Conservation Gates
- Run `1M`-transaction conservation stress (`G10`) and `100`-trader concurrent burst (`G14`) against the live server endpoint during `PENT-04` (`G18`).
