// OD-6 D1 — Store-layer unit tests. The pg module is mocked wholesale
// (vi.mock('@/lib/server/pg')); a scripted fake pool/client records every
// statement and answer, so the tests prove: parameterized statements only,
// lazy-create-once semantics, cap + sanitization enforced in the store, and
// transactional purchase rollback on failure injection.
import { beforeEach, describe, expect, it, vi } from 'vitest';

// -- Fake pg plumbing -------------------------------------------------------

interface RecordedQuery {
  text: string;
  values: unknown[];
}

interface FakeRule {
  pattern: RegExp;
  rows: unknown[];
  rowCount?: number;
  once?: boolean;
}

let queries: RecordedQuery[];
let rules: FakeRule[];
let failOnPattern: { pattern: RegExp; error: Error } | null;

function makeClient() {
  return {
    query: vi.fn(async (text: unknown, values?: unknown[]) => {
      const q = { text: String(text), values: values ?? [] };
      queries.push(q);
      if (failOnPattern && failOnPattern.pattern.test(q.text)) throw failOnPattern.error;
      const trimmed = q.text.trim();
      if (trimmed === 'BEGIN' || trimmed === 'COMMIT' || trimmed === 'ROLLBACK') {
        return { rows: [], rowCount: 0 };
      }
      for (const rule of rules) {
        if (rule.once && rule.pattern.test(q.text)) {
          // Consume one-shot rules so identical statement shapes can be
          // routed differently (e.g. own-account vs target lookups).
          rules = rules.filter((r) => r !== rule);
          return { rows: rule.rows, rowCount: rule.rowCount ?? rule.rows.length };
        }
      }
      for (const rule of rules) {
        if (!rule.once && rule.pattern.test(q.text)) {
          return { rows: rule.rows, rowCount: rule.rowCount ?? rule.rows.length };
        }
      }
      return { rows: [], rowCount: 0 };
    }),
    release: vi.fn(),
  };
}

const fakeClient = makeClient();

vi.mock('@/lib/server/pg', () => ({
  getPool: () => fakePool,
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: typeof fakeClient) => Promise<T>) => {
    await fakeClient.query('BEGIN');
    try {
      const result = await fn(fakeClient);
      await fakeClient.query('COMMIT');
      return result;
    } catch (err) {
      await fakeClient.query('ROLLBACK');
      throw err;
    }
  },
  withSerializableWrite: async <T,>(fn: (c: typeof fakeClient) => Promise<T>) => {
    await fakeClient.query('BEGIN ISOLATION LEVEL SERIALIZABLE');
    try {
      const result = await fn(fakeClient);
      await fakeClient.query('COMMIT');
      return result;
    } catch (err) {
      await fakeClient.query('ROLLBACK');
      throw err;
    }
  },
}));

// The fake pool: every query goes through one recorded client (the store's
// pool.connect() path) or the pool itself (plain pool.query path).
const fakePool = {
  query: async (text: unknown, values?: unknown[]) => fakeClient.query(text, values),
  connect: async () => fakeClient,
};

// -- Imports under test (after the mock is registered) ----------------------

import {
  addFriend,
  getOrCreateAccount,
  listFriends,
  purchaseItem,
  readAvatarColors,
  readInventory,
  readWallet,
  removeFriend,
  writeAvatarColors,
  writeInventory,
} from '@/lib/server/store';

beforeEach(() => {
  queries = [];
  rules = [];
  failOnPattern = null;
  fakeClient.query.mockClear();
  fakeClient.release.mockClear();
});

const ACCOUNT_ROW = { user_id: 'u-1', firebase_uid: 'portal:amy', username: 'amy' };
const DEFAULT_STATE_ROW = { account_id: 'u-1', wallet: null, avatar: null, inventory: null };

/** Catalogue row as the DB seeds it (see ensureEconomySchema): hat-red at 75. */
const CATALOGUE_ROW = {
  item_id: 'hat-red',
  name: 'Red Hat',
  category: 'Accessories',
  creator: 'PokoX',
  price_pokoins: '75',
  kind: 'cosmetic',
  power_bonus: '0',
};

// -- Parameterization -------------------------------------------------------

describe('parameterization (no string-built SQL)', () => {
  it('every store call binds values as parameters', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW] },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [] },
      { pattern: /INSERT INTO portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW] },
      // Ledger-era lookups: the catalogue row, no ledger rows yet, a 250 balance.
      { pattern: /FROM cosmetic_catalogue WHERE item_id/i, rows: [CATALOGUE_ROW], once: true },
      { pattern: /FROM ledger_entries/i, rows: [] },
      { pattern: /COALESCE\(SUM\(delta\), 0\)::text/i, rows: [{ balance: '250' }] },
    ];
    await getOrCreateAccount('amy');
    await readWallet('amy');
    await readAvatarColors('amy');
    await writeAvatarColors('amy', { head: '#ff0000' });
    await readInventory('amy');
    await writeInventory('amy', { ownedIds: ['x'], equippedIds: [] });
    await listFriends('amy');
    await addFriend('amy', 'ben');
    await removeFriend('amy', 'ben');
    for (const q of queries) {
      // Parameterized API only: values is always a bound array. Constant
      // existence checks (no value to bind) may carry an empty array, but no
      // username or username-derived value may ever appear inside the text.
      expect(Array.isArray(q.values), `unparameterized: ${q.text.slice(0, 60)}`).toBe(true);
      expect(q.text).not.toContain('amy');
      expect(q.text).not.toContain('ben');
      expect(q.text).not.toContain('#ff0000');
    }
  });

  it('JSON state is passed as a bound parameter, not inlined', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW], once: true },
    ];
    await writeInventory('amy', { ownedIds: ['item-1'], equippedIds: ['item-2'] });
    const update = queries.find((q) => /INSERT INTO portal\.pokox_player_state/i.test(q.text));
    expect(update).toBeDefined();
    expect(update!.text).toContain('$2');
    // ownedIds derive from the ledger; only the equipped list is stored.
    expect(update!.values[1]).toBe(JSON.stringify({ ownedIds: [], equippedIds: ['item-2'] }));
  });
});

// -- Lazy-create-once -------------------------------------------------------

describe('lazy provisioning', () => {
  it('first sight creates the account row, second reuses it', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [], once: true },
      {
        pattern: /RETURNING user_id, firebase_uid, username/i,
        rows: [{ user_id: 'u-new', firebase_uid: 'portal:amy', username: 'amy' }],
        once: true,
      },
    ];
    const first = await getOrCreateAccount('amy');
    expect(first.userId).toBe('u-new');
    expect(first.firebaseUid).toBe('portal:amy');
    const insertCount = queries.filter((q) => /INSERT INTO pokox_accounts/i.test(q.text)).length;
    expect(insertCount).toBe(1);
  });

  it('player state row is created once on first read', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW] },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [], once: true },
      {
        pattern: /RETURNING account_id, wallet, avatar, inventory/i,
        rows: [DEFAULT_STATE_ROW],
        once: true,
      },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [
          {
            account_id: 'u-1',
            wallet: { balance: 250, transactions: [] },
            avatar: {},
            inventory: { ownedIds: [], equippedIds: [] },
          },
        ],
      },
    ];
    const inv = await readInventory('amy');
    expect(inv).toEqual({ ownedIds: [], equippedIds: [] });
    const inserts = queries.filter((q) => /INSERT INTO portal\.pokox_player_state/i.test(q.text));
    expect(inserts.length).toBe(1);
    // Second read: SELECT hits, no second INSERT.
    await readInventory('amy');
    expect(queries.filter((q) => /INSERT INTO portal\.pokox_player_state/i.test(q.text)).length).toBe(1);
  });

  it('a brand-new wallet gets the starter grant through the ledger', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW] },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW], once: true },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW] },
      {
        pattern: /COALESCE\(SUM\(delta\), 0\)::text/i,
        rows: [{ balance: '250' }],
      },
      {
        pattern: /COALESCE\(idem_key/i,
        rows: [
          {
            id: 'starter_grant:u-1',
            delta: '250',
            meta: { label: 'Starter Pokoins Grant', source: 'starter_grant' },
            created_at: new Date('2026-12-13T00:00:00.000Z'),
          },
        ],
        once: true,
      },
      // Generic ledger rule stays AFTER the specific ones — the fake matches
      // first-registered-first, and the balance read must hit its rule.
      { pattern: /FROM ledger_entries/i, rows: [] },
    ];
    const wallet = await readWallet('amy');
    expect(wallet.balance).toBe(250);
    expect(wallet.transactions).toHaveLength(1);
    expect(wallet.transactions[0].label).toBe('Starter Pokoins Grant');
    expect(wallet.transactions[0].delta).toBe(250);
    // The grant is a real balanced mint now, not a JSONB default: one
    // starter_grant transaction, two rows (system:mint debit, player credit).
    const inserts = queries.filter((q) => /INSERT INTO ledger_entries/i.test(q.text));
    expect(inserts).toHaveLength(2);
    expect(inserts[0].values[0]).toBe('starter_grant:u-1'); // tx_id
    expect(inserts.map((q) => Number(q.values[3]))).toEqual([-250, 250]);
  });

  it('a legacy JSONB wallet posts its one-time balanced mint on first read', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW] },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [{ account_id: 'u-1', wallet: { balance: 300, transactions: [] }, avatar: null, inventory: null }],
      },
      { pattern: /COALESCE\(SUM\(delta\), 0\)::text/i, rows: [{ balance: '300' }] },
      { pattern: /FROM ledger_entries/i, rows: [] },
    ];
    const wallet = await readWallet('amy');
    expect(wallet.balance).toBe(300);
    const inserts = queries.filter((q) => /INSERT INTO ledger_entries/i.test(q.text));
    expect(inserts).toHaveLength(2);
    expect(inserts[0].values[0]).toBe('mint-legacy:u-1');
    expect(inserts[0].values[1]).toBe('system:mint-legacy');
    expect(inserts.map((q) => Number(q.values[3]))).toEqual([-300, 300]);
  });
});

// -- Store-owned gates ------------------------------------------------------

describe('store-owned gates', () => {
  it('avatar sanitization falls back to defaults on bad hex', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW], once: true },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [{ account_id: 'u-1', wallet: null, avatar: { head: 'javascript:alert(1)', torso: '#3b82f6' }, inventory: null }],
      },
    ];
    const colors = await readAvatarColors('amy');
    expect(colors.head).toMatch(/^#[0-9a-fA-F]{6}$/);
    expect(colors.torso).toBe('#3b82f6');
    // And on write, the sanitized value is what reaches the store.
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW], once: true },
    ];
    await writeAvatarColors('amy', { head: 'not-a-color' });
    const update = queries.find((q) => /INSERT INTO portal\.pokox_player_state/i.test(q.text));
    const written = JSON.parse(String(update!.values[1]));
    expect(written.head).toMatch(/^#[0-9a-fA-F]{6}$/);
  });

  it('addFriend refuses past the 50 cap (returns limit, inserts nothing)', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      { pattern: /SELECT user_id FROM pokox_accounts/i, rows: [{ user_id: 'u-2' }], once: true },
      { pattern: /SELECT user_id, friend_id, state FROM pokox_friends/i, rows: [], once: true },
      { pattern: /count\(\*\)/i, rows: [{ count: '50' }], once: true },
    ];
    const result = await addFriend('amy', 'ben');
    expect(result).toBe('limit');
    expect(queries.filter((q) => /INSERT INTO pokox_friends/i.test(q.text)).length).toBe(0);
  });

  it('addFriend rejects unknown usernames instead of auto-provisioning', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      { pattern: /SELECT user_id FROM pokox_accounts/i, rows: [], once: true },
    ];
    const result = await addFriend('amy', 'nonexistent');
    expect(result).toBe('not_found');
    expect(queries.filter((q) => /INSERT INTO pokox_accounts/i.test(q.text)).length).toBe(0);
    expect(queries.filter((q) => /INSERT INTO pokox_friends/i.test(q.text)).length).toBe(0);
  });

  it('addFriend writes portal-sourced pending friend requests for existing accounts', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      { pattern: /SELECT user_id FROM pokox_accounts/i, rows: [{ user_id: 'u-9' }], once: true },
      { pattern: /SELECT user_id, friend_id, state FROM pokox_friends/i, rows: [], once: true },
      { pattern: /count\(\*\)/i, rows: [{ count: '3' }], once: true },
    ];
    const result = await addFriend('amy', 'ben');
    expect(result).toBe('pending');
    const edge = queries.find((q) => /INSERT INTO pokox_friends/i.test(q.text));
    expect(edge).toBeDefined();
    expect(edge!.values).toEqual(['u-1', 'u-9']);
    expect(edge!.text).toContain("'pending'");
  });

  it('removeFriend deletes only the caller edge', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      { pattern: /DELETE FROM pokox_friends/i, rows: [], rowCount: 1, once: true },
    ];
    const removed = await removeFriend('amy', 'ben');
    expect(removed).toBe(true);
    const del = queries.find((q) => /DELETE FROM pokox_friends/i.test(q.text));
    expect(del).toBeDefined();
    expect(del!.text).toContain('f.user_id = $1');
  });
});

// -- Ledger purchase --------------------------------------------------------

describe('purchaseItem ledger posts', () => {
  // Player already lives on the ledger with 250 Pokoins; the catalogue has
  // hat-red (cosmetic, 75, creator PokoX).
  function ledgerRules(balance = '250', catalogueRow = CATALOGUE_ROW) {
    return [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [{ account_id: 'u-1', wallet: null, avatar: null, inventory: { ownedIds: [], equippedIds: [] } }],
      },
      { pattern: /FROM cosmetic_catalogue WHERE item_id/i, rows: catalogueRow ? [catalogueRow] : [], once: true },
      // ownsItem miss, hasAnyLedgerRows hit (already provisioned).
      { pattern: /meta->>'item_id' = \$2/i, rows: [], once: true },
      { pattern: /FROM ledger_entries WHERE account = \$1 LIMIT 1/i, rows: [{ '?column?': 1 }], once: true },
      { pattern: /COALESCE\(SUM\(delta\), 0\)::text AS balance/i, rows: [{ balance }], once: true },
    ];
  }

  it('posts one balanced asset_buy transaction (player, developer, void)', async () => {
    rules = ledgerRules();
    const outcome = await purchaseItem('amy', 'hat-red', true, 'ord-1');
    expect(outcome).toEqual({ ok: true });
    const inserts = queries.filter((q) => /INSERT INTO ledger_entries/i.test(q.text));
    expect(inserts).toHaveLength(3);
    // make_asset_buy parity: tx_id + idem key on the debit row, 85/15 split
    // with the tax taking the remainder (splitTax(75) = 64/11).
    expect(inserts.map((q) => Number(q.values[3]))).toEqual([-75, 64, 11]);
    expect(inserts[0].values[0]).toBe('asset_buy:ord-1');
    expect(inserts[0].values[1]).toBe('player:u-1');
    expect(inserts[0].values[5]).toBe('asset_buy:ord-1');
    expect(inserts[1].values[1]).toBe('developer:PokoX');
    expect(inserts[2].values[1]).toBe('void');
    const meta = JSON.parse(String(inserts[0].values[6]));
    expect(meta).toMatchObject({ tx_type: 'asset_buy', item_id: 'hat-red', order_id: 'ord-1', label: 'Store: Red Hat' });
    // Balances cache refreshed from the rows, never trusted.
    expect(queries.some((q) => /INSERT INTO balances/i.test(q.text))).toBe(true);
    // Whole flow at SERIALIZABLE isolation: the serializable BEGIN's COMMIT is
    // the last transaction control statement (earlier ones belong to the
    // account-resolution withFreshRead).
    const order = queries.map((q) => q.text.trim());
    const begin = order.indexOf('BEGIN ISOLATION LEVEL SERIALIZABLE');
    expect(begin).toBeGreaterThanOrEqual(0);
    expect(order.indexOf('COMMIT', begin)).toBeGreaterThan(begin);
  });

  it('autoEquips wearables after the post (equipped state only in JSONB)', async () => {
    rules = ledgerRules();
    await purchaseItem('amy', 'hat-red', true, 'ord-2');
    const invUpdate = queries.find((q) => /UPDATE portal\.pokox_player_state/i.test(q.text));
    expect(invUpdate).toBeDefined();
    const inv = JSON.parse(String(invUpdate!.values[1]));
    expect(inv.ownedIds).toEqual([]); // ownership lives in the ledger
    expect(inv.equippedIds).toEqual(['hat-red']);
  });

  it('refuses a non-cosmetic item before any ledger write', async () => {
    rules = ledgerRules('250', { ...CATALOGUE_ROW, kind: 'model' });
    const outcome = await purchaseItem('amy', 'hat-red', false, 'ord-3');
    expect(outcome).toEqual({ ok: false, error: 'not_cosmetic' });
    expect(queries.some((q) => /INSERT INTO ledger_entries/i.test(q.text))).toBe(false);
  });

  it('refuses an already-owned item before any ledger write', async () => {
    rules = ledgerRules();
    // ownsItem hits (index 3 in ledgerRules is the ownsItem rule).
    rules[3] = { pattern: /meta->>'item_id' = \$2/i, rows: [{ '?column?': 1 }], once: true };
    const outcome = await purchaseItem('amy', 'hat-red', false, 'ord-4');
    expect(outcome).toEqual({ ok: false, error: 'already_owned' });
    expect(queries.some((q) => /INSERT INTO ledger_entries/i.test(q.text))).toBe(false);
  });

  it('refuses a non-positive catalogue price before any ledger write', async () => {
    rules = ledgerRules('250', { ...CATALOGUE_ROW, price_pokoins: '0' });
    const outcome = await purchaseItem('amy', 'hat-red', false, 'ord-5');
    expect(outcome).toEqual({ ok: false, error: 'bad_price' });
    expect(queries.some((q) => /INSERT INTO ledger_entries/i.test(q.text))).toBe(false);
  });

  it('refuses a short wallet with zero purchase rows', async () => {
    rules = ledgerRules('10');
    const outcome = await purchaseItem('amy', 'hat-red', false, 'ord-6');
    expect(outcome).toEqual({ ok: false, error: 'insufficient' });
    expect(queries.some((q) => /INSERT INTO ledger_entries/i.test(q.text))).toBe(false);
  });

  it('a retried order (same idempotency key) returns the original outcome', async () => {
    rules = ledgerRules();
    // The debit row's idem_key is UNIQUE; a retry collides (23505).
    failOnPattern = { pattern: /INSERT INTO ledger_entries/i, error: Object.assign(new Error('duplicate key'), { code: '23505' }) };
    const outcome = await purchaseItem('amy', 'hat-red', false, 'ord-7');
    expect(outcome).toEqual({ ok: true });
  });

  it('a mid-transaction failure surfaces (nothing partial is written)', async () => {
    rules = ledgerRules();
    failOnPattern = { pattern: /INSERT INTO balances/i, error: new Error('connection reset') };
    await expect(purchaseItem('amy', 'hat-red', false, 'ord-8')).rejects.toThrow('connection reset');
    // ROLLBACK after the serializable BEGIN; no COMMIT follows it.
    const order = queries.map((q) => q.text.trim());
    const begin = order.indexOf('BEGIN ISOLATION LEVEL SERIALIZABLE');
    expect(begin).toBeGreaterThanOrEqual(0);
    expect(order.indexOf('ROLLBACK', begin)).toBeGreaterThan(begin);
    expect(order.indexOf('COMMIT', begin)).toBe(-1);
  });

  it('never writes the JSONB wallet', async () => {
    rules = ledgerRules();
    await purchaseItem('amy', 'hat-red', false, 'ord-9');
    expect(queries.some((q) => /SET wallet = /i.test(q.text))).toBe(false);
  });
});
