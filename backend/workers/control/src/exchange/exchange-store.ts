// OD-4 P5 D2 — Postgres persistence for the live Exchange (spec D2 of the
// OD-4 blueprint). The C++ ShareExchange (server/economy/exchange.cpp) stays
// the tested reference implementation; this store mirrors its exact order
// shapes where the live routes run:
//   - list: the seller's shares move to `escrow:<listing id>` in one balanced
//     share_entries transaction (GAME-09), the listing row opens — a listing
//     can never be filled twice
//   - fill: atomic dual-ledger order — the Pokoins split (buyer −gross,
//     seller +net, void +tax, sinks.cpp make_share_sell parity) and the escrow
//     → buyer share transfer post in one SERIALIZABLE transaction or neither
//     survives; retried order ids return the original outcome (ECO-02)
//   - cancel: escrow resolves back to the seller, the listing closes
//   - a settled fill runs the EXC-06 wash window (wash-trade.ts); a flagged
//     pair opens exactly one fraud case in the `cases` table (ECO-06: signals
//     freeze, never ban), the suspects' open listings freeze with escrow
//     resolved back via the balanced path, and every transition appends to
//     audit_log. An overturn (unfreeze) posts make_reversal parity — the
//     flagged trades' Pokoins rows negated under `reversal:<idem>` keys — and
//     re-opens the frozen listings, restoring pre-trade balances.
//
// Conservation discipline (plan-21, per D1's adapter): whole validated
// transactions only — the builders reject unbalanced input before any row is
// written; SERIALIZABLE transactions; per-row UNIQUE idem_key as the retry
// guard; balances derived from ledger_entries (the `balances` cache is
// refreshed, never trusted).
//
// Account naming follows D1: `player:<user_id>` from pokox_accounts (the
// pseudonym-compatible naming migration 0006 requires), `escrow:<listing>`,
// `void`. The 18+ legal lookup bridges the two Postgres trees the same way
// until identity unification: pokox_accounts.user_id is stored as users.handle
// (backend tree, migration 0006's user_legal_state), so the legal row is
// reachable by the opaque account id without any PII joining.
import { canAccessExchange, canExecutePokoinsTx, type CurrencyGateReason, type AgeTier } from './legal-gate.ts';
import { breakerCheck, exceedsPosition, type MarketGuardReason } from './market-guard.ts';
import { washWindow, type WashTradeRecord } from './wash-trade.ts';
import {
  reviewPriority,
  tradeTrustBand,
  tradeTrustScore,
  zeroTraderRecord,
  type TraderRecord,
  type TradeTrustBand,
} from './trade-trust.ts';

export type { AgeTier, CurrencyGateReason, MarketGuardReason, TradeTrustBand, TraderRecord };

/** Structural client: the pg Pool satisfies this; tests can substitute. */
export interface SqlExecutor {
  query<T extends Record<string, unknown> = Record<string, unknown>>(
    text: string,
    values?: readonly unknown[],
  ): Promise<{ rows: T[] }>;
}

/** Transaction-scoped access. SERIALIZABLE per plan-21's economy discipline. */
export interface ExchangeSql {
  query<T extends Record<string, unknown> = Record<string, unknown>>(
    text: string,
    values?: readonly unknown[],
  ): Promise<{ rows: T[] }>;
  transaction<T>(fn: (tx: SqlExecutor) => Promise<T>): Promise<T>;
}

export class ExchangeSqlError extends Error {
  readonly pgCode?: string;

  constructor(message: string, pgCode?: string) {
    super(message);
    this.pgCode = pgCode;
  }
}

/** Wraps a pg Pool in the ExchangeSql shape (pg imported lazily by the caller). */
export function pgExchangeSql(pool: {
  connect(): Promise<{
    query<T extends Record<string, unknown> = Record<string, unknown>>(
      text: string,
      values?: readonly unknown[],
    ): Promise<{ rows: T[] }>;
    release(): void;
  }>;
}): ExchangeSql {
  return {
    async query(text, values) {
      const client = await pool.connect();
      try {
        return await client.query(text, values);
      } finally {
        client.release();
      }
    },
    async transaction<T>(fn: (tx: SqlExecutor) => Promise<T>): Promise<T> {
      // P6 D2: bounded retry on Postgres 40001 (serialization failure). Under
      // concurrent bursts the SERIALIZABLE order transactions legitimately
      // collide; without a retry every collision surfaced as a 409
      // ledger_rejected to a player whose order posted nothing. Rerunning is
      // safe — the per-row UNIQUE idem_key turns an already-posted row into a
      // no-op, so a retry can never double-post — and nothing partial was
      // written (the transaction rolled back). Five attempts with jittered
      // backoff; exhaustion surfaces as the honest serialization_failure.
      const kSerializableRetries = 5;
      for (let attempt = 0;; ++attempt) {
        if (attempt > 0) {
          await new Promise((r) => setTimeout(r, attempt * 20 + Math.random() * 20));
        }
        const client = await pool.connect();
        try {
          await client.query('BEGIN ISOLATION LEVEL SERIALIZABLE');
          try {
            const result = await fn(client);
            await client.query('COMMIT');
            return result;
          } catch (err) {
            try {
              await client.query('ROLLBACK');
            } catch {
              // connection already gone; nothing to roll back
            }
            throw err;
          }
        } catch (err) {
          const code = (err as { code?: string }).code;
          if (code === '40001') {
            if (attempt + 1 < kSerializableRetries) continue;
            // Serialization failure: nothing partial was written; the caller
            // sees the honest refusal rather than a half-order.
            throw new ExchangeSqlError('serialization_failure', code);
          }
          throw err;
        } finally {
          client.release();
        }
      }
    },
  };
}

// -- Order result/error vocabulary -------------------------------------------

/** Machine reason codes: the C++ OrderError/TradeError names, plus the route
 * gate reasons from legal-gate.ts. */
export type ExchangeError =
  | 'unknown_account'
  | 'exchange_disabled'
  | 'age_restricted'
  | 'device_trust_required'
  | 'p2p_transfer_blocked'
  | 'daily_tx_limit'
  | 'unknown_game'
  | 'invalid_order'
  | 'bad_price'
  | 'insufficient_balance'
  | 'duplicate'
  | 'breaker_tripped'
  | 'position_cap'
  | 'not_listing_seller'
  | 'listing_not_open'
  | 'unknown_case'
  | 'ledger_rejected';

export type ExchangeResult<T> = { ok: true; value: T } | { ok: false; error: ExchangeError };

function ok<T>(value: T): ExchangeResult<T> {
  return { ok: true, value };
}

function refuse<T>(error: ExchangeError): ExchangeResult<T> {
  return { ok: false, error };
}

// -- Pure order builders (sinks.cpp / idempotency.cpp parity) ----------------

/** sinks.cpp round_ratio: symmetric round-half-up. */
export function roundRatio(amount: number, numerator: number, denominator: number): number {
  if (denominator === 0) return 0;
  const scaled = amount * numerator;
  if (scaled >= 0) return Math.floor((scaled + denominator / 2) / denominator);
  return -Math.floor((-scaled + denominator / 2) / denominator);
}

/** ECO-04: 85% stays with the seller/developer, void takes the remainder. */
export function splitTax(price: number): { kept: number; tax: number } {
  if (price <= 0) return { kept: 0, tax: 0 };
  const kept = roundRatio(price, 100 - 15, 100);
  return { kept, tax: price - kept };
}

export function playerAccountName(userId: string): string {
  return `player:${userId}`;
}

export function escrowAccountName(listingId: number | string): string {
  return `escrow:${listingId}`;
}

export interface LedgerRowDraft {
  account: string;
  accountType: 'player' | 'developer' | 'system' | 'void' | 'escrow';
  delta: number;
  idemKey: string;
  meta?: Record<string, unknown>;
}

/** make_share_sell parity: buyer pays gross, seller keeps 85%, void takes 15%. */
export function buildShareSell(input: {
  sellerAccount: string;
  buyerAccount: string;
  gross: number;
  orderId: string;
  listingId: number;
  trade: { game: string; buyer: string; seller: string; price_milli: number; quantity: number; pair: string };
}): LedgerRowDraft[] {
  const { kept, tax } = splitTax(input.gross);
  const base = `share_fill:${input.orderId}`;
  return [
    {
      account: input.buyerAccount,
      accountType: 'player',
      delta: -input.gross,
      idemKey: base, // the C++ order id guard, on the debit row
      meta: { label: 'Shares filled', order_id: input.orderId, listing_id: input.listingId, trade: input.trade },
    },
    { account: input.sellerAccount, accountType: 'player', delta: kept, idemKey: `${base}:seller`, meta: { order_id: input.orderId } },
    { account: 'void', accountType: 'void', delta: tax, idemKey: `${base}:void`, meta: { order_id: input.orderId } },
  ];
}

/** Whole-transaction validation before any row is written (Ledger::post parity). */
export function assertPostable(rows: LedgerRowDraft[]): void {
  if (rows.length < 2) throw new Error('empty_tx');
  let sum = 0;
  for (const row of rows) {
    if (!row.idemKey) throw new Error('missing_idem_key');
    sum += row.delta;
  }
  if (sum !== 0) throw new Error('unbalanced');
}

async function postRows(tx: SqlExecutor, txId: string, rows: LedgerRowDraft[]): Promise<void> {
  assertPostable(rows);
  for (const row of rows) {
    await tx.query(
      `INSERT INTO ledger_entries (tx_id, account, account_type, delta, currency, idem_key, meta)
       VALUES ($1, $2, $3, $4, 'pokoins', $5, $6)`,
      [txId, row.account, row.accountType, row.delta, row.idemKey, JSON.stringify(row.meta ?? {})],
    );
  }
}

async function postShareRows(
  tx: SqlExecutor,
  gameId: number,
  txId: string,
  rows: Array<{ account: string; delta: number; idemKey: string; price: number }>,
): Promise<void> {
  let sum = 0;
  for (const row of rows) {
    sum += row.delta;
    await tx.query(
      `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
       VALUES ($1, $2, $3, $4, $5, $6)`,
      [txId, gameId, row.account, row.delta, row.price, row.idemKey],
    );
  }
  if (sum !== 0) throw new Error('unbalanced_share_tx');
}

/** The `balances` cache is refreshed from the rows, never trusted on read, and
 * only mirrors non-negative balances (same posture as D1's adapter: system
 * accounts legitimately run negative and the cache's CHECK >= 0 would reject
 * them; the CHECK still gets the last word for any account that must stay
 * non-negative because its upsert simply never happens for a negative sum). */
async function refreshBalances(tx: SqlExecutor, accounts: string[]): Promise<void> {
  for (const account of new Set(accounts)) {
    await tx.query(
      `INSERT INTO balances (account, balance, updated_at)
       SELECT $1, s.total, now()
         FROM (SELECT COALESCE(SUM(delta), 0) AS total FROM ledger_entries WHERE account = $1) s
        WHERE s.total >= 0
       ON CONFLICT (account) DO UPDATE SET balance = EXCLUDED.balance, updated_at = now()`,
      [account],
    );
  }
}

// -- Wire-facing value types --------------------------------------------------

export interface ResolvedAccount {
  userId: string;
  account: string;
}

export interface ListingView {
  listingId: number;
  game: string;
  seller: string;
  shares: number;
  pricePerShare: number;
  status: string;
}

export interface ListOutcome {
  listing: ListingView;
}

export interface FillOutcome {
  listingId: number;
  orderId: string;
  txId: string;
  shares: number;
  gross: number;
  net: number;
  tax: number;
  /** Set when the settled trade tripped the EXC-06 wash window and opened a case. */
  fraudCaseId?: number;
  idempotentReplay?: boolean;
}

export interface CancelOutcome {
  listingId: number;
  status: 'cancelled';
}

export interface FreezeOutcome {
  caseId: number;
  frozenListingIds: number[];
}

export interface UnfreezeOutcome {
  caseId: number;
  reversedTxIds: string[];
  reopenedListingIds: number[];
}

const MAX_SAFE_ORDER_VALUE = Number.MAX_SAFE_INTEGER;

// -- The store ----------------------------------------------------------------

export class ExchangeStore {
  private readonly sql: ExchangeSql;

  constructor(sql: ExchangeSql) {
    this.sql = sql;
  }

  // Route preflight (reads only — a refused caller costs zero writes) ------

  async resolveAccount(firebaseSub: string): Promise<ExchangeResult<ResolvedAccount>> {
    const res = await this.sql.query<{ user_id: string }>(
      `SELECT user_id FROM pokox_accounts WHERE firebase_uid = $1`,
      [firebaseSub],
    );
    const row = res.rows[0];
    if (!row) return refuse('unknown_account');
    return ok({ userId: row.user_id, account: playerAccountName(row.user_id) });
  }

  /**
   * The three post-account gates in one round trip. Each keeps its exact
   * per-gate predicate — before the OD-5 D2 collapse they cost one pool
   * checkout apiece, and every checkout queues behind the pool:
   *   - age tier: user_legal_state (backend tree) reached through the
   *     users.handle = pokox_accounts.user_id bridge. No legal row — including
   *     an account never registered in the backend tree — means never verified
   *     as 18+, so the gate fails closed.
   *   - device trust (G5 step-up): fail-closed on any doubt, including an
   *     absent fingerprint.
   *   - velocity: the caller's distinct ledger transactions today.
   */
  private async gateSnapshot(input: {
    userId: string;
    ledgerAccount: string;
    deviceFingerprint: string;
  }): Promise<{ ageTier: AgeTier | null; deviceTrusted: boolean; dailyTxCount: number }> {
    const res = await this.sql.query<{
      age_tier: string | null;
      trust_level: number | null;
      device_ids: string[] | null;
      daily_tx_count: string;
    }>(
      `SELECT s.age_tier,
              a.trust_level,
              a.device_ids,
              (SELECT COUNT(DISTINCT tx_id)::text
                 FROM ledger_entries
                WHERE account = $2 AND created_at >= date_trunc('day', now())) AS daily_tx_count
         FROM pokox_accounts a
         LEFT JOIN users u ON u.handle = a.user_id
         LEFT JOIN user_legal_state s ON s.user_id = u.id
        WHERE a.user_id = $1`,
      [input.userId, input.ledgerAccount],
    );
    const row = res.rows[0];
    const tier = row?.age_tier;
    return {
      ageTier: tier === 'adult_18_plus' || tier === 'teen_13_17' ? tier : null,
      deviceTrusted:
        input.deviceFingerprint !== '' &&
        Number(row?.trust_level) >= 2 &&
        (row?.device_ids ?? []).includes(input.deviceFingerprint),
      dailyTxCount: Number(row?.daily_tx_count ?? '0'),
    };
  }

  /** The full pre-trade gate in the spec's order. Returns the caller's
   * accounts, or the machine reason the route must refuse with. Two pool
   * checkouts: the account resolution, then the three gates together. */
  async preflightTrade(input: {
    firebaseSub: string;
    deviceFingerprint: string;
    isP2pTransfer?: boolean;
  }): Promise<ExchangeResult<ResolvedAccount>> {
    const account = await this.resolveAccount(input.firebaseSub);
    if (!account.ok) return account;
    const gate = await this.gateSnapshot({
      userId: account.value.userId,
      ledgerAccount: account.value.account,
      deviceFingerprint: input.deviceFingerprint,
    });
    const ageReason = canAccessExchange(gate.ageTier);
    if (ageReason) return refuse(ageReason);
    if (!gate.deviceTrusted) {
      return refuse('device_trust_required');
    }
    const currencyReason = canExecutePokoinsTx({
      isP2pTransfer: input.isP2pTransfer ?? false,
      userTxCountToday: gate.dailyTxCount,
    });
    if (currencyReason) return refuse(currencyReason);
    return account;
  }

  // Orders -------------------------------------------------------------------

  /** GAME-09: a holder lists shares; they move to escrow until fill or cancel. */
  async list(input: {
    account: ResolvedAccount;
    gameSlug: string;
    count: number;
    pricePerShare: number;
  }): Promise<ExchangeResult<ListOutcome>> {
    const { count, pricePerShare } = input;
    if (!Number.isSafeInteger(count) || count <= 0 || !Number.isSafeInteger(pricePerShare) || pricePerShare <= 0) {
      return refuse('invalid_order');
    }
    try {
      const value = await this.sql.transaction(async (tx) => {
        const game = await this.gameBySlug(tx, input.gameSlug);
        if (!game) throw new ExchangeRefusal('unknown_game');

        const held = await this.shareBalance(tx, game.id, input.account.account);
        if (held < count) throw new ExchangeRefusal('insufficient_balance');

        const inserted = await tx.query<{ id: string }>(
          `INSERT INTO share_listings (game_id, seller_account, shares, price, status)
           VALUES ($1, $2, $3, $4, 'open')
           RETURNING id`,
          [game.id, input.account.account, count, pricePerShare],
        );
        const listingId = Number(inserted.rows[0].id);
        const escrow = escrowAccountName(listingId);
        await postShareRows(tx, game.id, `share_escrow:${listingId}`, [
          { account: input.account.account, delta: -count, idemKey: `share_escrow:${listingId}:out`, price: pricePerShare },
          { account: escrow, delta: count, idemKey: `share_escrow:${listingId}:in`, price: pricePerShare },
        ]);
        return {
          listing: {
            listingId,
            game: game.slug,
            seller: input.account.account,
            shares: count,
            pricePerShare,
            status: 'open',
          },
        };
      });
      return ok(value);
    } catch (err) {
      return refusalFrom(err);
    }
  }

  /**
   * Whole-listing fill: the atomic dual-ledger order. Both ledgers post or
   * neither survives; a retried order id returns the original outcome.
   */
  async fill(input: {
    account: ResolvedAccount;
    listingId: number;
    orderId: string;
  }): Promise<ExchangeResult<FillOutcome>> {
    if (!input.orderId || !Number.isSafeInteger(input.listingId)) return refuse('invalid_order');
    try {
      const value = await this.sql.transaction(async (tx) => {
        // ECO-02: the idem key decides. A retried order returns the original
        // outcome — the double-credit guard rejects the double posting.
        const replay = await this.replayFill(tx, input.orderId);
        if (replay) return replay;

        const listing = await tx.query<{
          id: string;
          game_id: string;
          slug: string;
          seller_account: string;
          shares: string;
          price: string;
          status: string;
        }>(
          `SELECT l.id, l.game_id, g.slug, l.seller_account, l.shares, l.price, l.status
             FROM share_listings l JOIN games g ON g.id = l.game_id
            WHERE l.id = $1
           FOR UPDATE OF l`,
          [input.listingId],
        );
        const row = listing.rows[0];
        if (!row) throw new ExchangeRefusal('invalid_order');
        if (row.status !== 'open') throw new ExchangeRefusal('listing_not_open');

        const sellerAccount = row.seller_account;
        const buyerAccount = input.account.account;
        if (buyerAccount === sellerAccount) throw new ExchangeRefusal('invalid_order'); // EXC-06 self-trade

        const shares = Number(row.shares);
        const price = Number(row.price);
        if (!Number.isSafeInteger(shares) || shares <= 0 || !Number.isSafeInteger(price) || price <= 0) {
          throw new ExchangeRefusal('bad_price');
        }
        if (price > MAX_SAFE_ORDER_VALUE / shares) throw new ExchangeRefusal('invalid_order');
        const gross = price * shares;

        const buyerBalance = await this.pokoinBalance(tx, buyerAccount);
        if (buyerBalance < gross) throw new ExchangeRefusal('insufficient_balance');

        // EXC-04 MarketGuard: breaker first, then position cap.
        const gameId = Number(row.game_id);
        const reference = await this.breakerReference(tx, gameId);
        const breaker = breakerCheck(price, reference);
        if (breaker) throw new ExchangeRefusal(breaker);
        const issued = await this.issuedShares(tx, gameId);
        const heldBuyer = await this.shareBalance(tx, gameId, buyerAccount);
        if (exceedsPosition(heldBuyer, shares, issued)) throw new ExchangeRefusal('position_cap');

        // The Pokoins split (make_share_sell) and the escrow → buyer share
        // transfer post as one atomic order; any rejection rolls both back.
        const tradeMeta = {
          game: row.slug,
          buyer: buyerAccount,
          seller: sellerAccount,
          price_milli: price * 1000,
          quantity: shares,
          pair: pairKey(buyerAccount, sellerAccount),
        };
        const txId = `share_fill:${input.orderId}`;
        await postRows(tx, txId, buildShareSell({ sellerAccount, buyerAccount, gross, orderId: input.orderId, trade: tradeMeta, listingId: input.listingId }));
        const escrow = escrowAccountName(input.listingId);
        await postShareRows(tx, gameId, `share_fill_shares:${input.orderId}`, [
          { account: escrow, delta: -shares, idemKey: `share_fill_shares:${input.orderId}:escrow`, price },
          { account: buyerAccount, delta: shares, idemKey: `share_fill_shares:${input.orderId}:buyer`, price },
        ]);
        await tx.query(`UPDATE share_listings SET status = 'filled', updated_at = now() WHERE id = $1`, [input.listingId]);
        await refreshBalances(tx, [buyerAccount, sellerAccount, 'void']);

        // EXC-06 on the live path: observe the settled trade; a flagged pair
        // freezes — signals never ban (ECO-06).
        const fraudCaseId = await this.observeWash(tx, {
          game: row.slug,
          gameId,
          buyer: buyerAccount,
          seller: sellerAccount,
          priceMilli: price * 1000,
          quantity: shares,
          atMs: Date.now(),
          txId,
        });

        const { kept, tax } = splitTax(gross);
        return {
          listingId: input.listingId,
          orderId: input.orderId,
          txId,
          shares,
          gross,
          net: kept,
          tax,
          ...(fraudCaseId !== undefined ? { fraudCaseId } : {}),
        };
      });
      return ok(value);
    } catch (err) {
      return refusalFrom(err);
    }
  }

  /** Cancels an open listing and returns the escrowed shares to the seller. */
  async cancel(input: { account: ResolvedAccount; listingId: number }): Promise<ExchangeResult<CancelOutcome>> {
    if (!Number.isSafeInteger(input.listingId)) return refuse('invalid_order');
    try {
      const value = await this.sql.transaction(async (tx) => {
        const listing = await tx.query<{ id: string; game_id: string; seller_account: string; shares: string; price: string; status: string }>(
          `SELECT id, game_id, seller_account, shares, price, status FROM share_listings WHERE id = $1 FOR UPDATE`,
          [input.listingId],
        );
        const row = listing.rows[0];
        if (!row) throw new ExchangeRefusal('invalid_order');
        if (row.seller_account !== input.account.account) throw new ExchangeRefusal('not_listing_seller');
        if (row.status !== 'open') throw new ExchangeRefusal('listing_not_open');

        const shares = Number(row.shares);
        const price = Number(row.price);
        const escrow = escrowAccountName(input.listingId);
        await postShareRows(tx, Number(row.game_id), `share_cancel:${input.listingId}`, [
          { account: escrow, delta: -shares, idemKey: `share_cancel:${input.listingId}:escrow`, price },
          { account: input.account.account, delta: shares, idemKey: `share_cancel:${input.listingId}:seller`, price },
        ]);
        await tx.query(`UPDATE share_listings SET status = 'cancelled', updated_at = now() WHERE id = $1`, [input.listingId]);
        return { listingId: input.listingId, status: 'cancelled' as const };
      });
      return ok(value);
    } catch (err) {
      return refusalFrom(err);
    }
  }

  /** Public read: the open book for a game slug, newest first. */
  async book(gameSlug: string): Promise<ExchangeResult<ListingView[]>> {
    const game = await this.gameBySlug(this.sql, gameSlug);
    if (!game) return refuse('unknown_game');
    const res = await this.sql.query<{
      id: string;
      seller_account: string;
      shares: string;
      price: string;
      status: string;
      created_at: string | Date;
    }>(
      `SELECT l.id, l.seller_account, l.shares, l.price, l.status
         FROM share_listings l
        WHERE l.game_id = $1 AND l.status = 'open'
        ORDER BY l.created_at DESC, l.id DESC`,
      [game.id],
    );
    return ok(
      res.rows.map((row) => ({
        listingId: Number(row.id),
        game: game.slug,
        seller: row.seller_account,
        shares: Number(row.shares),
        pricePerShare: Number(row.price),
        status: row.status,
      })),
    );
  }

  // Fraud freeze / overturn ----------------------------------------------------

  /**
   * The live effect of a fraud case: the named accounts' open listings
   * suspend — escrow resolves back to the seller via the balanced path — and
   * every transition lands in audit_log. Reversible: the case row carries the
   * listing ids and evidence tx ids the overturn needs.
   *
   * Standalone entry point (its own transaction); the fill path uses
   * freezeSuspectsTx directly — a second transaction inside the open fill
   * transaction would deadlock against the fill's own row locks.
   */
  async freezeSuspects(input: {
    gameId: number;
    game: string;
    suspects: string[];
    evidenceTxIds: string[];
    subject: string;
  }): Promise<ExchangeResult<FreezeOutcome>> {
    try {
      const value = await this.sql.transaction((tx) => this.freezeSuspectsTx(tx, input));
      return ok(value);
    } catch (err) {
      return refusalFrom(err);
    }
  }

  /** The freeze itself, on the caller's transaction. */
  private async freezeSuspectsTx(
    tx: SqlExecutor,
    input: {
      gameId: number;
      game: string;
      suspects: string[];
      evidenceTxIds: string[];
      subject: string;
    },
  ): Promise<FreezeOutcome> {

        const trust = await this.traderRecord(tx, input.suspects);
        const caseRow = await tx.query<{ id: string }>(
          `INSERT INTO cases (subject, signal, detail)
           VALUES ($1, 'wash_trade', $2)
           RETURNING id`,
          [
            input.subject,
            JSON.stringify({
              game: input.game,
              suspects: input.suspects,
              evidence_tx_ids: input.evidenceTxIds,
              review_priority: reviewPriority(trust),
              trust_band: tradeTrustBand(trust),
              trust_score: tradeTrustScore(trust),
              listing_ids: [],
            }),
          ],
        );
        const caseId = Number(caseRow.rows[0].id);

        const frozen: number[] = [];
        for (const suspect of input.suspects) {
          const open = await tx.query<{ id: string; shares: string; price: string }>(
            `SELECT id, shares, price FROM share_listings
              WHERE game_id = $1 AND seller_account = $2 AND status = 'open'
              FOR UPDATE`,
            [input.gameId, suspect],
          );
          for (const listing of open.rows) {
            const listingId = Number(listing.id);
            const shares = Number(listing.shares);
            const price = Number(listing.price);
            const escrow = escrowAccountName(listingId);
            // Balanced freeze: escrow resolves back to the seller; value moves
            // to nobody. The listing suspends.
            await postShareRows(tx, input.gameId, `share_freeze:${listingId}`, [
              { account: escrow, delta: -shares, idemKey: `share_freeze:${listingId}:escrow`, price },
              { account: suspect, delta: shares, idemKey: `share_freeze:${listingId}:seller`, price },
            ]);
            await tx.query(`UPDATE share_listings SET status = 'frozen', updated_at = now() WHERE id = $1`, [listingId]);
            frozen.push(listingId);
            await this.audit(tx, 'system:fraud-freeze', 'listing_frozen', `listing:${listingId}`, { case_id: caseId, seller: suspect, game: input.game });
          }
        }
        await tx.query(
          `UPDATE cases SET detail = jsonb_set(detail, '{listing_ids}', $2::jsonb) WHERE id = $1`,
          [caseId, JSON.stringify(frozen)],
        );
        await this.audit(tx, 'system:fraud-freeze', 'fraud_case_opened', `case:${caseId}`, {
          subject: input.subject,
          suspects: input.suspects,
          evidence_tx_ids: input.evidenceTxIds,
          frozen_listings: frozen,
        });
        return { caseId, frozenListingIds: frozen };
  }

  /**
   * Overturn: make_reversal parity — every flagged trade's Pokoins rows are
   * negated under `reversal:<idem>` keys (unique, so an overturn posts once) —
   * the frozen listings re-open with escrow re-held, the case closes, and
   * every transition appends to audit_log. Pre-trade balances are restored.
   */
  async unfreeze(input: { caseId: number; actor: string }): Promise<ExchangeResult<UnfreezeOutcome>> {
    if (!Number.isSafeInteger(input.caseId)) return refuse('unknown_case');
    try {
      const value = await this.sql.transaction(async (tx) => {
        const caseRow = await tx.query<{ id: string; state: string; detail: Record<string, unknown> }>(
          `SELECT id, state, detail FROM cases WHERE id = $1 FOR UPDATE`,
          [input.caseId],
        );
        const row = caseRow.rows[0];
        if (!row) throw new ExchangeRefusal('unknown_case');
        if (row.state === 'closed') throw new ExchangeRefusal('unknown_case');

        const evidence = (row.detail.evidence_tx_ids as string[] | undefined) ?? [];
        const reversedTxIds: string[] = [];
        for (let i = 0; i < evidence.length; i++) {
          const evidenceTx = evidence[i];
          const rows = await tx.query<{
            account: string;
            account_type: string;
            delta: string;
            idem_key: string | null;
            meta: Record<string, unknown>;
          }>(
            `SELECT account, account_type, delta, idem_key, meta FROM ledger_entries WHERE tx_id = $1 ORDER BY id`,
            [evidenceTx],
          );
          if (rows.rows.length === 0) continue;
          const reversalTx = `reversal:${input.caseId}:${i}`;
          // make_reversal: negate every settled row; the idem keys are the
          // original's with the reversal prefix, so an overturn posts once.
          const drafts: LedgerRowDraft[] = [];
          for (const entry of rows.rows) {
            const origKey = entry.idem_key;
            if (!origKey) continue;
            const reversalKey = `reversal:${origKey}`;
            const exists = await tx.query(`SELECT 1 FROM ledger_entries WHERE idem_key = $1`, [reversalKey]);
            if (exists.rows.length > 0) continue;
            drafts.push({
              account: entry.account,
              accountType: entry.account_type as LedgerRowDraft['accountType'],
              delta: -Number(entry.delta),
              idemKey: reversalKey,
              meta: { label: 'Fraud reversal', case_id: input.caseId, reversed_tx_id: evidenceTx },
            });
          }
          if (drafts.length === 0) continue;
          await postRows(tx, reversalTx, drafts);
          await refreshBalances(tx, drafts.map((d) => d.account));
          reversedTxIds.push(evidenceTx);
        }

        const frozenListings = (row.detail.listing_ids as number[] | undefined) ?? [];
        const reopened: number[] = [];
        for (const listingId of frozenListings) {
          const listing = await tx.query<{ game_id: string; seller_account: string; shares: string; price: string; status: string }>(
            `SELECT game_id, seller_account, shares, price, status FROM share_listings WHERE id = $1 FOR UPDATE`,
            [listingId],
          );
          const l = listing.rows[0];
          if (!l || l.status !== 'frozen') continue;
          const shares = Number(l.shares);
          const price = Number(l.price);
          const escrow = escrowAccountName(listingId);
          await postShareRows(tx, Number(l.game_id), `share_unfreeze:${listingId}`, [
            { account: l.seller_account, delta: -shares, idemKey: `share_unfreeze:${listingId}:seller`, price },
            { account: escrow, delta: shares, idemKey: `share_unfreeze:${listingId}:escrow`, price },
          ]);
          await tx.query(`UPDATE share_listings SET status = 'open', updated_at = now() WHERE id = $1`, [listingId]);
          reopened.push(listingId);
          await this.audit(tx, input.actor, 'listing_unfrozen', `listing:${listingId}`, { case_id: input.caseId, seller: l.seller_account });
        }

        await tx.query(`UPDATE cases SET state = 'closed' WHERE id = $1`, [input.caseId]);
        await this.audit(tx, input.actor, 'fraud_case_closed', `case:${input.caseId}`, {
          reversed_tx_ids: reversedTxIds,
          reopened_listings: reopened,
        });
        return { caseId: input.caseId, reversedTxIds, reopenedListingIds: reopened };
      });
      return ok(value);
    } catch (err) {
      return refusalFrom(err);
    }
  }

  // Internal helpers -----------------------------------------------------------

  private async audit(tx: SqlExecutor, actor: string, action: string, subject: string, detail: Record<string, unknown>): Promise<void> {
    await tx.query(`INSERT INTO audit_log (actor, action, subject, detail) VALUES ($1, $2, $3, $4)`, [
      actor,
      action,
      subject,
      JSON.stringify(detail),
    ]);
  }

  private async gameBySlug(tx: SqlExecutor, slug: string) {
    const res = await tx.query<{ id: string; slug: string }>(`SELECT id, slug FROM games WHERE slug = $1`, [slug]);
    const row = res.rows[0];
    return row ? { id: Number(row.id), slug: row.slug } : null;
  }

  private async shareBalance(tx: SqlExecutor, gameId: number, account: string): Promise<number> {
    const res = await tx.query<{ s: string }>(
      `SELECT COALESCE(SUM(delta), 0)::text AS s FROM share_entries WHERE game_id = $1 AND account = $2`,
      [gameId, account],
    );
    return Number(res.rows[0]?.s ?? '0');
  }

  /** Shares in circulation for the game — the position-cap denominator. */
  private async issuedShares(tx: SqlExecutor, gameId: number): Promise<number> {
    const res = await tx.query<{ s: string }>(
      `SELECT COALESCE(SUM(delta), 0)::text AS s FROM share_entries WHERE game_id = $1`,
      [gameId],
    );
    return Number(res.rows[0]?.s ?? '0');
  }

  private async pokoinBalance(tx: SqlExecutor, account: string): Promise<number> {
    const res = await tx.query<{ s: string }>(
      `SELECT COALESCE(SUM(delta), 0)::text AS s FROM ledger_entries WHERE account = $1`,
      [account],
    );
    return Number(res.rows[0]?.s ?? '0');
  }

  /** market.hpp reference(): the oldest observed trade still inside the
   * 24-hour window, or 0 when none is. Observations are the buyer-side rows
   * of settled fills (share_fill_shares:*:buyer), escrow rows excluded. */
  private async breakerReference(tx: SqlExecutor, gameId: number): Promise<number> {
    const res = await tx.query<{ price: string }>(
      `SELECT price FROM share_entries
        WHERE game_id = $1 AND delta > 0 AND account NOT LIKE 'escrow:%'
          AND idem_key LIKE 'share\\_fill\\_shares:%:buyer'
          AND created_at > now() - interval '24 hours'
        ORDER BY created_at ASC, id ASC
        LIMIT 1`,
      [gameId],
    );
    return Number(res.rows[0]?.price ?? '0');
  }

  /** ECO-02 replay: the original outcome of a retried order id, read back from
   * the settled rows. */
  private async replayFill(tx: SqlExecutor, orderId: string): Promise<FillOutcome | null> {
    const res = await tx.query<{ delta: string; meta: Record<string, unknown>; tx_id: string }>(
      `SELECT delta, meta, tx_id FROM ledger_entries WHERE idem_key = $1`,
      [`share_fill:${orderId}`],
    );
    const row = res.rows[0];
    if (!row) return null;
    const trade = row.meta?.trade as { quantity?: number; price_milli?: number } | undefined;
    const gross = -Number(row.delta);
    const { kept, tax } = splitTax(gross);
    return {
      listingId: Number(row.meta?.listing_id ?? 0),
      orderId,
      txId: row.tx_id,
      shares: Number(trade?.quantity ?? 0),
      gross,
      net: kept,
      tax,
      idempotentReplay: true,
    };
  }

  /** EXC-06 observe: the wash window over the pair's settled trades; a flagged
   * pair (self-trade flags at once) opens at most one case per (pair, game). */
  private async observeWash(
    tx: SqlExecutor,
    trade: { game: string; gameId: number; buyer: string; seller: string; priceMilli: number; quantity: number; atMs: number; txId: string },
  ): Promise<number | undefined> {
    const selfTrade = trade.buyer === trade.seller;
    const pair = pairKey(trade.buyer, trade.seller);

    let flaggedTxIds: string[] = [];
    if (selfTrade) {
      flaggedTxIds = [trade.txId];
    } else {
      const history = await tx.query<{ tx_id: string; meta: Record<string, unknown>; created_at: string | Date }>(
        `SELECT tx_id, meta, created_at FROM ledger_entries
          WHERE account_type = 'player' AND delta < 0
            AND idem_key LIKE 'share\\_fill:%'
            AND meta->'trade'->>'pair' = $1
            AND meta->'trade'->>'game' = $2
            AND created_at > now() - interval '24 hours'
          ORDER BY created_at DESC, id DESC
          LIMIT 12`,
        [pair, trade.game],
      );
      // washWindow walks newest→oldest: the query is newest-first, so the
      // records pass through in oldest→newest order and the walk starts at
      // the array's end — C++ rbegin parity.
      const records: WashTradeRecord[] = history.rows
        .map((row) => ({
          buyer: String((row.meta?.trade as { buyer?: string } | undefined)?.buyer ?? ''),
          priceMilli: Number((row.meta?.trade as { price_milli?: number } | undefined)?.price_milli ?? 0),
          atMs: new Date(row.created_at).getTime(),
        }))
        .reverse();
      const window = washWindow(records);
      if (window.length === 0) return undefined;
      // The flagged window is the newest `window.length` settled fills of the
      // pair — exactly the query's first rows; the reversal is order-insensitive.
      flaggedTxIds = history.rows.slice(0, window.length).map((row) => row.tx_id);
    }

    // One case per (pair, game), ever — C++ FraudMonitor's dedup key.
    const existing = await tx.query<{ id: string }>(
      `SELECT id FROM cases WHERE signal = 'wash_trade' AND subject = $1 AND detail->>'game' = $2 LIMIT 1`,
      [pair, trade.game],
    );
    if (existing.rows.length > 0) return undefined;

    const suspects = selfTrade ? [trade.buyer] : dedupe([trade.buyer, trade.seller]);
    // On the caller's transaction: opening a second transaction inside the
    // fill would deadlock against the fill's own row locks.
    const freeze = await this.freezeSuspectsTx(tx, {
      gameId: trade.gameId,
      game: trade.game,
      suspects,
      evidenceTxIds: flaggedTxIds,
      subject: pair,
    });
    return freeze.caseId;
  }

  /** EXC-08 counters for the review queue, derived from settled fills. */
  private async traderRecord(tx: SqlExecutor, accounts: string[]): Promise<TraderRecord> {
    const record = zeroTraderRecord();
    let trades = 0;
    const counterparties = new Set<string>();
    for (const account of accounts) {
      const res = await tx.query<{ n: string; counterpart: string | null }>(
        `SELECT COUNT(*)::text AS n, meta->'trade'->>'buyer' AS counterpart
           FROM ledger_entries
          WHERE account_type = 'player'
            AND idem_key LIKE 'share\\_fill:%'
            AND (meta->'trade'->>'seller' = $1 OR meta->'trade'->>'buyer' = $1)
          GROUP BY meta->'trade'->>'buyer'`,
        [account],
      );
      for (const row of res.rows) {
        trades += Number(row.n);
        if (row.counterpart && row.counterpart !== account) counterparties.add(row.counterpart);
      }
    }
    record.settledTrades = trades;
    record.distinctCounterparties = counterparties.size;
    record.washFlags = 1;
    return record;
  }
}

/** Internal control-flow marker: a refusal thrown from inside a transaction. */
export class ExchangeRefusal extends Error {
  readonly reason: ExchangeError;

  constructor(reason: ExchangeError) {
    super(reason);
    this.reason = reason;
  }
}

function refusalFrom(err: unknown): ExchangeResult<never> {
  if (err instanceof ExchangeRefusal) return refuse(err.reason);
  if (err instanceof ExchangeSqlError) return refuse('ledger_rejected');
  // Conservation guards (assertPostable and friends) and unexpected SQL
  // failures propagate: never swallow an error into a fake refusal.
  throw err;
}

/** The C++ WashTradeGuard group key: buyer/seller sorted, '|' joined. */
export function pairKey(a: string, b: string): string {
  return a < b ? `${a}|${b}` : `${b}|${a}`;
}

function dedupe(values: string[]): string[] {
  return [...new Set(values)];
}

/** Convenience: build the store over a pg Pool (pg imported lazily by callers). */
export function exchangeStoreOverPool(pool: Parameters<typeof pgExchangeSql>[0]): ExchangeStore {
  return new ExchangeStore(pgExchangeSql(pool));
}
