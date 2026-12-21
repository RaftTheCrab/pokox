// OD-4 P5 D1 — DB-backed economy integration: migration up + reconciliation on
// a seeded database (plan-21 discipline), the wallet-cutover rehearsal
// (migrate → reconcile → restart → reconcile), purchase conservation through
// the real store, and idem-key retry semantics — all against real Postgres.
// Self-skips without POKOX_PG_URI, so a bare `vitest run` stays hermetic; the
// CI job (.github/workflows/pr.yml, node-portal) provides the service DB and
// applies the backend migrations before this suite runs.
import { readFileSync, readdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { randomUUID } from 'node:crypto';
import { afterAll, beforeAll, describe, expect, it } from 'vitest';
import { Pool } from 'pg';

import { ensureSchema, resetPoolForTests } from '@/lib/server/pg';
import { ensureEconomySchema, playerAccountName, reconcileLedger } from '@/lib/server/ledger';
import { purchaseItem, readInventory, readWallet } from '@/lib/server/store';
import { migrateLegacyWallets } from '@/lib/server/wallet-migration';
import { STORE_ITEMS } from '@/lib/data/store';

const DB_URI = process.env.POKOX_PG_URI ?? '';

// Local dev Postgres needs no TLS; Aiven does.
const pool = new Pool({
  connectionString: DB_URI || undefined,
  ssl: DB_URI && !/localhost|127\.0\.0\.1/.test(DB_URI) ? { rejectUnauthorized: false } : undefined,
  max: 2,
});

/** Mirrors backend/storage/postgres/migrate.sh bookkeeping exactly (same
 * schema_migrations table, same names), for runs where the shell script has
 * not been applied yet. */
async function applyBackendMigrations(): Promise<void> {
  await pool.query(
    `CREATE TABLE IF NOT EXISTS schema_migrations (
       name TEXT PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT now())`,
  );
  const dir = resolve(process.cwd(), '../backend/storage/postgres/migrations');
  for (const file of readdirSync(dir).filter((f) => f.endsWith('.sql')).sort()) {
    const applied = await pool.query('SELECT 1 FROM schema_migrations WHERE name = $1', [file]);
    if (applied.rows.length > 0) continue;
    await pool.query(readFileSync(resolve(dir, file), 'utf8'));
    await pool.query('INSERT INTO schema_migrations (name) VALUES ($1)', [file]);
  }
}

/** The host's identity tables (pokox_accounts/pokox_friends) — the portal
 * store and the ledger adapter both key accounts on them. The files are
 * idempotent (CREATE TABLE IF NOT EXISTS). The OD-7 host schema-move is a
 * deployment concern, not a store concern: the portal's own migration tree
 * (0003) alters pokox_accounts unqualified, so the seeded DB keeps the
 * default search_path layout. */
async function applyHostIdentityMigrations(): Promise<void> {
  // The host runner bootstrap: its migration ledger (kSchemaMigrationsTableSql)
  // exists before any migration — portal 0003-0006 record into it.
  await pool.query(
    `CREATE TABLE IF NOT EXISTS pokox_schema_migrations (
       version int PRIMARY KEY, name text NOT NULL,
       applied_at timestamptz NOT NULL DEFAULT now())`,
  );
  const dir = resolve(process.cwd(), '../server/identity/migrations');
  for (const file of ['0001_accounts.sql', '0002_friends.sql']) {
    await pool.query(readFileSync(resolve(dir, file), 'utf8'));
  }
}

async function seedLegacyPlayer(username: string, balance: number): Promise<string> {
  const userId = `u-${randomUUID()}`;
  await pool.query(
    `INSERT INTO pokox_accounts (user_id, firebase_uid, username) VALUES ($1, $2, $3)`,
    [userId, `portal:${username}`, username],
  );
  await pool.query(
    `INSERT INTO portal.pokox_player_state (account_id, wallet) VALUES ($1, $2)`,
    [userId, JSON.stringify({ balance, transactions: [] })],
  );
  return userId;
}

async function ledgerSum(account: string): Promise<number> {
  const res = await pool.query<{ s: string }>(
    `SELECT COALESCE(SUM(delta), 0)::text AS s FROM ledger_entries WHERE account = $1`,
    [account],
  );
  return Number(res.rows[0].s);
}

describe.skipIf(DB_URI === '')('economy ledger (Postgres)', () => {
  beforeAll(async () => {
    await applyHostIdentityMigrations();
    await ensureSchema();
    await applyBackendMigrations();
    await ensureEconomySchema();
  });
  afterAll(async () => {
    await pool.end();
  });

  it('the backend migrations applied, including 0007_exchange', async () => {
    const res = await pool.query<{ name: string }>(
      `SELECT name FROM schema_migrations WHERE name LIKE '0007%'`,
    );
    expect(res.rows.map((r) => r.name)).toContain('0007_exchange.sql');
  });

  it('seeds the catalogue from STORE_ITEMS so purchases validate server-side', async () => {
    const res = await pool.query<{ n: string }>(`SELECT count(*)::text AS n FROM cosmetic_catalogue`);
    expect(Number(res.rows[0].n)).toBeGreaterThanOrEqual(STORE_ITEMS.length);
    const hat = await pool.query<{ price_pokoins: string; kind: string }>(
      `SELECT price_pokoins::text, kind FROM cosmetic_catalogue WHERE item_id = 'builder-hardhat'`,
    );
    expect(hat.rows[0]).toEqual({ price_pokoins: '150', kind: 'cosmetic' });
  });

  it('migrates a legacy wallet as one balanced transaction (no value minted or lost)', async () => {
    const username = `mig-${randomUUID()}`;
    const userId = await seedLegacyPlayer(username, 300);
    const report = await migrateLegacyWallets(pool);
    expect(report.migrated).toBeGreaterThanOrEqual(1);

    const player = playerAccountName(userId);
    await expect(ledgerSum(player)).resolves.toBe(300);
    await expect(ledgerSum('system:mint-legacy')).resolves.toBeLessThanOrEqual(-300);

    // Every tx_id sums to zero; the whole ledger sums to zero; the cache agrees.
    const reconciliation = await reconcileLedger(pool);
    expect(reconciliation.perTxViolations).toEqual([]);
    expect(reconciliation.cacheMismatches).toEqual([]);
    expect(reconciliation.total).toBe(0);

    // Served balance == SUM(delta) for the account.
    const wallet = await readWallet(username);
    expect(wallet.balance).toBe(await ledgerSum(player));
  });

  it('rehearses the cutover: migrate → reconcile → restart → reconcile', async () => {
    const username = `reh-${randomUUID()}`;
    const userId = await seedLegacyPlayer(username, 175);
    await migrateLegacyWallets(pool);
    const balanceBefore = await ledgerSum(playerAccountName(userId));
    expect(balanceBefore).toBe(175);

    // "Restart": drop the cached pool so every reconnect re-derives from
    // ledger_entries alone (all value recoverable from the rows).
    resetPoolForTests();

    const second = await migrateLegacyWallets(pool);
    expect(second.migrated).toBe(0); // the idem guard skips everyone already migrated

    const reconciliation = await reconcileLedger(pool);
    expect(reconciliation.perTxViolations).toEqual([]);
    expect(reconciliation.cacheMismatches).toEqual([]);
    expect(reconciliation.total).toBe(0);
    await expect(ledgerSum(playerAccountName(userId))).resolves.toBe(balanceBefore);

    const wallet = await readWallet(username);
    expect(wallet.balance).toBe(175);
  });

  it('a purchase posts one conserved asset_buy transaction and derives ownership', async () => {
    const username = `buy-${randomUUID()}`;
    await seedLegacyPlayer(username, 300);
    const walletBefore = await readWallet(username);
    expect(walletBefore.balance).toBe(300);

    const orderId = randomUUID();
    const outcome = await purchaseItem(username, 'builder-hardhat', true, orderId);
    expect(outcome).toEqual({ ok: true });

    const tx = `asset_buy:${orderId}`;
    const rows = await pool.query<{ account: string; delta: string }>(
      `SELECT account, delta::text FROM ledger_entries WHERE tx_id = $1 ORDER BY id`,
      [tx],
    );
    expect(rows.rows.map((r) => [r.account, Number(r.delta)])).toEqual([
      [expect.stringMatching(/^player:u-/), -150],
      ['developer:PokoX', 128],
      ['void', 22],
    ]);
    // SUM(delta) == 0 for the purchase transaction.
    const sum = await pool.query<{ s: string }>(
      `SELECT SUM(delta)::text AS s FROM ledger_entries WHERE tx_id = $1`,
      [tx],
    );
    expect(Number(sum.rows[0].s)).toBe(0);

    // Ownership derives from the ledger; the wallet view shows the debit.
    const inv = await readInventory(username);
    expect(inv.ownedIds).toContain('builder-hardhat');
    const wallet = await readWallet(username);
    expect(wallet.balance).toBe(150);
    expect(wallet.transactions[0]).toMatchObject({ label: "Store: Builder's Hardhat", delta: -150 });
  });

  it('a retried purchase (same order id) posts once and returns the original outcome', async () => {
    const username = `retry-${randomUUID()}`;
    await seedLegacyPlayer(username, 300);
    const orderId = randomUUID();
    await expect(purchaseItem(username, 'builder-hardhat', false, orderId)).resolves.toEqual({ ok: true });

    // Simulate the client retrying after a lost response.
    await expect(purchaseItem(username, 'builder-hardhat', false, orderId)).resolves.toEqual({ ok: true });

    const count = await pool.query<{ n: string }>(
      `SELECT count(*)::text AS n FROM ledger_entries WHERE tx_id = $1`,
      [`asset_buy:${orderId}`],
    );
    expect(Number(count.rows[0].n)).toBe(3); // exactly one transaction's rows
    await expect(readWallet(username)).resolves.toMatchObject({ balance: 150 });
  });

  it('refusal paths (already-owned, non-cosmetic, insufficient) post zero rows', async () => {
    const username = `ref-${randomUUID()}`;
    await seedLegacyPlayer(username, 300);
    await expect(purchaseItem(username, 'builder-hardhat', false, randomUUID())).resolves.toEqual({ ok: true });

    // Already owned (a different order id — not an idem retry).
    await expect(purchaseItem(username, 'builder-hardhat', false, randomUUID()))
      .resolves.toEqual({ ok: false, error: 'already_owned' });
    // Non-cosmetic item (a model), zero-price: refused like the C++ ladder.
    await expect(purchaseItem(username, 'spawn-pad-v1', false, randomUUID()))
      .resolves.toEqual({ ok: false, error: 'not_cosmetic' });
    // Insufficient balance: seed the poor player and let their wallet
    // migration mint land BEFORE the baseline — the cutover mint is expected;
    // the refusal itself must post nothing.
    const poor = `poor-${randomUUID()}`;
    await seedLegacyPlayer(poor, 10);
    await readWallet(poor);
    const countBefore = await pool.query<{ n: string }>(`SELECT count(*)::text AS n FROM ledger_entries`);
    const before = Number(countBefore.rows[0].n);

    await expect(purchaseItem(poor, 'builder-hardhat', false, randomUUID()))
      .resolves.toEqual({ ok: false, error: 'insufficient' });

    const countAfter = await pool.query<{ n: string }>(`SELECT count(*)::text AS n FROM ledger_entries`);
    expect(Number(countAfter.rows[0].n)).toBe(before);
    expect(await reconcileLedger(pool)).toMatchObject({ perTxViolations: [], cacheMismatches: [], total: 0 });
  });

  it('a brand-new player gets the starter grant as a balanced mint', async () => {
    const username = `new-${randomUUID()}`;
    const wallet = await readWallet(username);
    expect(wallet.balance).toBe(250);
    expect(wallet.transactions[0]).toMatchObject({ label: 'Starter Pokoins Grant', delta: 250 });
    const res = await pool.query<{ account: string }>(
      `SELECT DISTINCT account FROM ledger_entries WHERE tx_id LIKE 'starter_grant:%' AND delta < 0`,
    );
    expect(res.rows.map((r) => r.account)).toContain('system:mint');
  });
});
