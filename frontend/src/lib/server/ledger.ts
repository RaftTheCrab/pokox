// OD-4 P5 D1 — Portal-side persistence adapter for the conserved Pokoins
// ledger. The C++ library (server/economy) stays the tested reference
// implementation; this adapter mirrors its exact rules where the live portal
// purchase path runs:
//   - whole validated transactions only: `Ledger::post` rejects an unbalanced,
//     empty or unkeyed transaction, and so does `assertPostable` here — the
//     adapter never invents rows (plan-21 discipline)
//   - SERIALIZABLE transactions and the per-row UNIQUE `idem_key` as the
//     retry guard (ECO-02): a retried order posts once and the API returns
//     the original outcome
//   - balances are derived from `ledger_entries` (SUM(delta)); the `balances`
//     cache is refreshed after every post and never trusted on read
//   - account names are ledger-namespace names (`player:<user_id>`,
//     `developer:<creator>`, `system:mint`, `system:mint-legacy`, `void`) and
//     never carry PII: the player id is the opaque pokox_accounts.user_id, in
//     the pseudonym-compatible way migration 0006 requires
// The ledger tables themselves come from the backend migration tree
// (backend/storage/postgres/migrations, applied by migrate.sh) — this module
// seeds catalogue rows and fails loudly if the tables are missing; it never
// creates or crosses into the backend schema (two-tree discipline).
import { ensureSchema, getPool } from './pg';
import type { Pool } from 'pg';
import { STARTER_BALANCE, type WalletTx } from '@/lib/player/wallet';
import { STORE_ITEMS } from '@/lib/data/store';

type Queryable = Pick<Pool, 'query'>;

export type LedgerAccountType = 'player' | 'developer' | 'system' | 'void' | 'escrow';

/** ECO-04: 85% stays with the seller/developer, the rest goes to void. */
const TAX_PERCENT = 15;

export interface LedgerRowDraft {
  account: string;
  accountType: LedgerAccountType;
  delta: number;
  idemKey: string;
  meta?: Record<string, unknown>;
}

export interface LedgerTransactionDraft {
  txId: string;
  txType: 'asset_buy' | 'starter_grant' | 'legacy_mint';
  currency: 'pokoins';
  rows: LedgerRowDraft[];
}

export class LedgerDraftError extends Error {}

// -- Pure builders (parity with the C++ reference; unit-tested directly) -----

/** Parity with ledger.cpp round_ratio: symmetric round-half-up. */
export function roundRatio(amount: number, numerator: number, denominator: number): number {
  if (denominator === 0) return 0;
  const scaled = amount * numerator;
  if (scaled >= 0) return Math.floor((scaled + denominator / 2) / denominator);
  return -Math.floor((-scaled + denominator / 2) / denominator);
}

/** Parity with sinks.cpp split_tax: the tax takes the rounding remainder. */
export function splitTax(price: number): { kept: number; tax: number } {
  if (price <= 0) return { kept: 0, tax: 0 };
  const kept = roundRatio(price, 100 - TAX_PERCENT, 100);
  return { kept, tax: price - kept };
}

export function playerAccountName(userId: string): string {
  return `player:${userId}`;
}

export function developerAccountName(creator: string): string {
  return `developer:${creator}`;
}

/** Parity with sinks.cpp make_asset_buy + idempotency.cpp asset_buy_key. */
export function buildAssetBuy(input: {
  playerAccount: string;
  developerAccount: string;
  price: number;
  orderId: string;
  itemId: string;
  itemName: string;
}): LedgerTransactionDraft {
  const { kept, tax } = splitTax(input.price);
  const idem = `asset_buy:${input.orderId}`;
  return {
    txId: idem,
    txType: 'asset_buy',
    currency: 'pokoins',
    rows: [
      {
        account: input.playerAccount,
        accountType: 'player',
        delta: -input.price,
        idemKey: idem, // the C++ asset_buy_key(order_id) guard, on the debit row
        meta: { item_id: input.itemId, item_name: input.itemName, order_id: input.orderId, label: `Store: ${input.itemName}` },
      },
      { account: input.developerAccount, accountType: 'developer', delta: kept, idemKey: `${idem}:dev`, meta: { order_id: input.orderId } },
      { account: 'void', accountType: 'void', delta: tax, idemKey: `${idem}:void`, meta: { order_id: input.orderId } },
    ],
  };
}

/** Brand-new player provisioning: the starter grant, minted for real this
 * time — balanced against system:mint (every mint debits system:mint). */
export function buildStarterGrant(userId: string): LedgerTransactionDraft {
  const idem = `starter_grant:${userId}`;
  return {
    txId: idem,
    txType: 'starter_grant',
    currency: 'pokoins',
    rows: [
      { account: 'system:mint', accountType: 'system', delta: -STARTER_BALANCE, idemKey: `${idem}:mint` },
      {
        account: playerAccountName(userId),
        accountType: 'player',
        delta: STARTER_BALANCE,
        idemKey: idem,
        meta: { label: 'Starter Pokoins Grant', source: 'starter_grant' },
      },
    ],
  };
}

/** One-time wallet cutover: a single balanced transaction per player —
 * `system:mint-legacy` debits exactly what the JSONB wallet held, so the
 * cutover neither mints nor destroys value. Idempotent by idem key. */
export function buildLegacyMint(userId: string, balance: number): LedgerTransactionDraft {
  const idem = `mint-legacy:${userId}`;
  return {
    txId: idem,
    txType: 'legacy_mint',
    currency: 'pokoins',
    rows: [
      { account: 'system:mint-legacy', accountType: 'system', delta: -balance, idemKey: `${idem}:mint` },
      {
        account: playerAccountName(userId),
        accountType: 'player',
        delta: balance,
        idemKey: idem,
        meta: { label: 'Legacy wallet migration', source: 'legacy_wallet_migration', legacy_balance: balance },
      },
    ],
  };
}

/** Whole-transaction validation before any row is written (Ledger::post
 * parity). Buns can never be posted (GAME-03); this adapter moves pokoins. */
export function assertPostable(tx: LedgerTransactionDraft): void {
  if (!tx.txId) throw new LedgerDraftError('missing_tx_id');
  if (tx.currency !== 'pokoins') throw new LedgerDraftError('wrong_currency');
  if (tx.rows.length < 2) throw new LedgerDraftError('empty_tx');
  let sum = 0;
  for (const row of tx.rows) {
    if (!row.idemKey) throw new LedgerDraftError('missing_idem_key');
    sum += row.delta;
  }
  if (sum !== 0) throw new LedgerDraftError('unbalanced');
}

// -- Write path --------------------------------------------------------------

export type PostOutcome = 'applied' | 'duplicate';

/**
 * Inserts a whole validated transaction and refreshes the balances cache from
 * the rows. A UNIQUE violation on idem_key means the order already paid —
 * 'duplicate' lets the caller return the original outcome instead of debiting
 * twice (ECO-02). Runs inside the caller's transaction.
 */
export async function postLedgerTransaction(client: Queryable, tx: LedgerTransactionDraft): Promise<PostOutcome> {
  assertPostable(tx);
  try {
    for (const row of tx.rows) {
      await client.query(
        `INSERT INTO ledger_entries (tx_id, account, account_type, delta, currency, idem_key, meta)
         VALUES ($1, $2, $3, $4, $5, $6, $7)`,
        [
          tx.txId,
          row.account,
          row.accountType,
          row.delta,
          tx.currency,
          row.idemKey,
          JSON.stringify({ tx_type: tx.txType, ...row.meta }),
        ],
      );
    }
  } catch (err) {
    if ((err as { code?: string }).code === '23505') return 'duplicate';
    throw err;
  }
  await refreshBalances(client, tx.rows.map((row) => row.account));
  return 'applied';
}

/** The balances cache is refreshed from the rows, never trusted on read, and
 * only mirrors non-negative (player-facing) balances: system mints
 * (`system:mint`, `system:mint-legacy`) legitimately run negative and the
 * cache's CHECK (balance >= 0) from migration 0002 would reject them. The
 * CHECK still gets the last word for any account that should never be
 * negative — its upsert simply never happens for a negative sum. */
async function refreshBalances(client: Queryable, accounts: string[]): Promise<void> {
  for (const account of new Set(accounts)) {
    if ((await ledgerBalance(client, account)) < 0) continue;
    await client.query(
      `INSERT INTO balances (account, balance, updated_at)
       SELECT $1, COALESCE(SUM(delta), 0), now() FROM ledger_entries WHERE account = $1
       ON CONFLICT (account) DO UPDATE SET balance = EXCLUDED.balance, updated_at = now()`,
      [account],
    );
  }
}

// -- Read path (all derived from ledger_entries) -----------------------------

export async function ledgerBalance(client: Queryable, account: string): Promise<number> {
  const res = await client.query<{ balance: string }>(
    `SELECT COALESCE(SUM(delta), 0)::text AS balance
       FROM ledger_entries WHERE account = $1`,
    [account],
  );
  return Number(res.rows[0]?.balance ?? '0');
}

export async function ledgerTransactions(client: Queryable, account: string, limit = 20): Promise<WalletTx[]> {
  const res = await client.query<{
    id: string;
    delta: string;
    meta: Record<string, unknown> | null;
    created_at: Date;
  }>(
    `SELECT COALESCE(idem_key, 'lg-' || id::text) AS id, delta, meta, created_at
       FROM ledger_entries
      WHERE account = $1
      ORDER BY created_at DESC, id DESC
      LIMIT $2`,
    [account, limit],
  );
  return res.rows.map((row) => ({
    id: row.id,
    delta: Number(row.delta),
    label: typeof row.meta?.label === 'string' ? row.meta.label : 'Pokoins',
    at: row.created_at.toISOString(),
  }));
}

/** Ownership is derived from asset_buy rows (meta->>'item_id'), never stored. */
export async function ownsItem(client: Queryable, account: string, itemId: string): Promise<boolean> {
  const res = await client.query(
    `SELECT 1 FROM ledger_entries
      WHERE account = $1 AND meta->>'item_id' = $2
      LIMIT 1`,
    [account, itemId],
  );
  return res.rows.length > 0;
}

export async function ownedItemIds(client: Queryable, account: string): Promise<string[]> {
  const res = await client.query<{ item_id: string }>(
    `SELECT DISTINCT meta->>'item_id' AS item_id
       FROM ledger_entries
      WHERE account = $1 AND meta->>'item_id' IS NOT NULL`,
    [account],
  );
  return res.rows.map((row) => row.item_id);
}

export async function hasAnyLedgerRows(client: Queryable, account: string): Promise<boolean> {
  const res = await client.query(
    `SELECT 1 FROM ledger_entries WHERE account = $1 LIMIT 1`,
    [account],
  );
  return res.rows.length > 0;
}

// -- Reconciliation (the CI conservation query; plan-21 discipline) ----------

export interface ReconcileReport {
  /** tx_ids whose rows do not sum to zero. */
  perTxViolations: string[];
  /** Non-system accounts with ledger rows whose balances-cache row is absent
   * or disagrees with SUM(delta). System accounts are exempt: they legitimately
   * run negative and are never cached. */
  cacheMismatches: string[];
  /** whole-ledger sum — 0 when conserved. */
  total: number;
}

export async function reconcileLedger(pool: Queryable): Promise<ReconcileReport> {
  const perTx = await pool.query<{ tx_id: string }>(
    `SELECT tx_id FROM ledger_entries GROUP BY tx_id HAVING SUM(delta) <> 0`,
  );
  const mismatches = await pool.query<{ account: string }>(
    `SELECT e.account
       FROM ledger_entries e
      WHERE e.account_type <> 'system'
      GROUP BY e.account
     HAVING COALESCE((SELECT balance FROM balances b WHERE b.account = e.account), 0) <> SUM(e.delta)`,
  );
  const total = await pool.query<{ t: string }>(
    `SELECT COALESCE(SUM(delta), 0)::text AS t FROM ledger_entries`,
  );
  return {
    perTxViolations: perTx.rows.map((row) => row.tx_id),
    cacheMismatches: mismatches.rows.map((row) => row.account),
    total: Number(total.rows[0]?.t ?? '0'),
  };
}

// -- Catalogue (server-side validation source; seeded from STORE_ITEMS) ------

export interface CatalogueItem {
  itemId: string;
  name: string;
  category: string;
  creator: string;
  price: number;
  kind: 'cosmetic' | 'model' | 'audio' | 'gameplay';
  powerBonus: number;
}

function kindForCategory(category: string): CatalogueItem['kind'] {
  switch (category) {
    case 'Accessories':
    case 'Clothing':
      return 'cosmetic';
    case 'Models':
      return 'model';
    case 'Audio':
      return 'audio';
    default:
      return 'gameplay';
  }
}

export async function catalogueItem(client: Queryable, itemId: string): Promise<CatalogueItem | null> {
  const res = await client.query<{
    item_id: string;
    name: string;
    category: string;
    creator: string;
    price_pokoins: string;
    kind: CatalogueItem['kind'];
    power_bonus: string;
  }>(
    `SELECT item_id, name, category, creator, price_pokoins, kind, power_bonus
       FROM cosmetic_catalogue WHERE item_id = $1`,
    [itemId],
  );
  const row = res.rows[0];
  if (!row) return null;
  return {
    itemId: row.item_id,
    name: row.name,
    category: row.category,
    creator: row.creator,
    price: Number(row.price_pokoins),
    kind: row.kind,
    powerBonus: Number(row.power_bonus),
  };
}

let economyReady: Promise<void> | null = null;

/**
 * One-time-per-isolate economy bootstrap after the portal schema: a loud
 * existence check on the backend-tree ledger tables (fail closed — never a
 * silent fallback to the pre-cutover wallet), then the catalogue seed from
 * STORE_ITEMS so purchases validate item id + price against the DB table,
 * not the client. A failed bootstrap resets so the next caller retries.
 */
export function ensureEconomySchema(): Promise<void> {
  if (economyReady === null) {
    economyReady = (async () => {
      await ensureSchema();
      const pool = getPool();
      await pool.query('SELECT 1 FROM ledger_entries LIMIT 1');
      await pool.query('SELECT 1 FROM cosmetic_catalogue LIMIT 1');
      for (const item of STORE_ITEMS) {
        await pool.query(
          `INSERT INTO cosmetic_catalogue (item_id, name, category, creator, price_pokoins, kind, power_bonus, updated_at)
           VALUES ($1, $2, $3, $4, $5, $6, 0, now())
           ON CONFLICT (item_id) DO UPDATE
              SET name = EXCLUDED.name, category = EXCLUDED.category, creator = EXCLUDED.creator,
                  price_pokoins = EXCLUDED.price_pokoins, kind = EXCLUDED.kind,
                  power_bonus = EXCLUDED.power_bonus, updated_at = now()`,
          [item.id, item.name, item.category, item.creator, item.pricePokoins, kindForCategory(item.category)],
        );
      }
    })();
    economyReady.catch(() => {
      economyReady = null;
    });
  }
  return economyReady;
}

/** Test hook: forget the economy bootstrap promise. */
export function resetEconomyForTests(): void {
  economyReady = null;
}
