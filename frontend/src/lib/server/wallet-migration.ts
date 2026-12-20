// OD-4 P5 D1 — One-time wallet cutover. Every player's pre-cutover JSONB
// wallet balance (portal.pokox_player_state.wallet) moves into the conserved
// ledger as one balanced transaction per player: `system:mint-legacy` debits
// exactly what the JSONB wallet held, the player account is credited the same
// amount — so no balance is minted or lost in the cutover. The per-row
// `idem_key` (`mint-legacy:<user_id>`) makes the migration idempotent: a
// re-run skips already-migrated players instead of double-crediting them.
//
// The store also provisions players lazily through the same builder on first
// wallet read or purchase, so the batch sweep here is the rehearsal/sweep
// path, not the only path. Pre-cutover inventory ownership is deliberately
// NOT carried over — ownedIds re-derive from ledger asset_buy rows per spec.
//
// Rehearsal discipline (plan-21): migrate → reconcile → restart → reconcile,
// asserted by tests/integration/economy-ledger.test.ts in CI on a seeded DB.
import type { Pool, PoolClient } from 'pg';
import { ensureSchema, withSerializableWrite } from './pg';
import {
  buildLegacyMint,
  ensureEconomySchema,
  hasAnyLedgerRows,
  postLedgerTransaction,
} from './ledger';

export interface LegacyMigrationReport {
  migrated: number;
  /** Already migrated (idem hit), zero balance, or no valid wallet JSON. */
  skipped: number;
}

/** Valid legacy balances only: finite, non-negative numbers. Null means the
 * wallet JSON is absent or malformed (the pre-cutover reader rendered the
 * starter default for those; the ledger provisions them with the starter
 * grant instead). */
export function validLegacyBalance(wallet: unknown): number | null {
  if (!wallet || typeof wallet !== 'object') return null;
  const balance = (wallet as { balance?: unknown }).balance;
  if (typeof balance !== 'number' || !Number.isFinite(balance) || balance < 0) return null;
  return balance;
}

/** Migrates every legacy wallet in one pass. Each player's cutover is its own
 * SERIALIZABLE transaction; a player already on the ledger (idem hit) counts
 * as skipped. */
export async function migrateLegacyWallets(pool: Pool): Promise<LegacyMigrationReport> {
  await ensureSchema();
  await ensureEconomySchema();
  const rows = await pool.query<{ account_id: string; wallet: unknown }>(
    `SELECT account_id, wallet
       FROM portal.pokox_player_state
      WHERE wallet IS NOT NULL`,
  );
  let migrated = 0;
  let skipped = 0;
  for (const row of rows.rows) {
    const balance = validLegacyBalance(row.wallet);
    if (balance === null || balance <= 0) {
      skipped += 1;
      continue;
    }
    const applied = await withSerializableWrite(async (client: PoolClient) => {
      if (await hasAnyLedgerRows(client, `player:${row.account_id}`)) return false;
      return (await postLedgerTransaction(client, buildLegacyMint(row.account_id, balance))) === 'applied';
    });
    if (applied) migrated += 1;
    else skipped += 1;
  }
  return { migrated, skipped };
}
