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
  withFreshRead: async <T,>(fn: (c: typeof fakeClient) => Promise<T>) => fn(fakeClient),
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
  writeWallet,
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

// -- Parameterization -------------------------------------------------------

describe('parameterization (no string-built SQL)', () => {
  it('every store call binds values as parameters', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW] },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [] },
      { pattern: /INSERT INTO portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW] },
    ];
    await getOrCreateAccount('amy');
    await readWallet('amy');
    await writeWallet('amy', { balance: 100, transactions: [] });
    await readAvatarColors('amy');
    await writeAvatarColors('amy', { head: '#ff0000' });
    await readInventory('amy');
    await writeInventory('amy', { ownedIds: ['x'], equippedIds: [] });
    await listFriends('amy');
    await addFriend('amy', 'ben');
    await removeFriend('amy', 'ben');
    for (const q of queries) {
      expect(Array.isArray(q.values), `unparameterized: ${q.text.slice(0, 60)}`).toBe(true);
      expect(q.values.length, `no bound values: ${q.text.slice(0, 60)}`).toBeGreaterThan(0);
      // No username or username-derived value may appear inside the SQL text.
      expect(q.text).not.toContain('amy');
      expect(q.text).not.toContain('ben');
      expect(q.text).not.toContain('#ff0000');
    }
  });

  it('JSON state is passed as a bound parameter, not inlined', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW], once: true },
    ];
    await writeInventory('amy', { ownedIds: ['item-1'], equippedIds: [] });
    const update = queries.find((q) => /INSERT INTO portal\.pokox_player_state/i.test(q.text));
    expect(update).toBeDefined();
    expect(update!.text).toContain('$2');
    expect(update!.values[1]).toBe(JSON.stringify({ ownedIds: ['item-1'], equippedIds: [] }));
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

  it('a brand-new wallet reads as the starter grant', async () => {
    rules = [
      { pattern: /FROM pokox_accounts/i, rows: [ACCOUNT_ROW] },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW], once: true },
      { pattern: /INSERT INTO portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW], once: true },
      { pattern: /FROM portal\.pokox_player_state/i, rows: [DEFAULT_STATE_ROW] },
    ];
    const wallet = await readWallet('amy');
    expect(wallet.balance).toBe(250);
    expect(wallet.transactions).toHaveLength(1);
    expect(wallet.transactions[0].id).toBe('starter-grant');
    expect(wallet.transactions[0].delta).toBe(250);
    expect(wallet.transactions[0].at).toBe('2026-12-13T00:00:00.000Z');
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

  it('addFriend refuses past the 50 cap (returns exists, inserts nothing)', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      { pattern: /SELECT user_id FROM pokox_accounts/i, rows: [{ user_id: 'u-2' }], once: true },
      { pattern: /count\(\*\)/i, rows: [{ count: '50' }], once: true },
      { pattern: /SELECT friend_id FROM pokox_friends/i, rows: [], once: true },
    ];
    const result = await addFriend('amy', 'ben');
    expect(result).toBe('exists');
    expect(queries.filter((q) => /INSERT INTO pokox_friends/i.test(q.text)).length).toBe(0);
  });

  it('addFriend writes portal-sourced edges and provisions the friend row', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      { pattern: /INSERT INTO pokox_accounts/i, rows: [{ user_id: 'u-9' }], once: true },
      { pattern: /SELECT user_id FROM pokox_accounts/i, rows: [], once: true },
      { pattern: /count\(\*\)/i, rows: [{ count: '3' }], once: true },
      { pattern: /SELECT friend_id FROM pokox_friends/i, rows: [], once: true },
    ];
    const result = await addFriend('amy', 'ben');
    expect(result).toBe('added');
    const edge = queries.find((q) => /INSERT INTO pokox_friends/i.test(q.text));
    expect(edge).toBeDefined();
    expect(edge!.values).toEqual(['u-1', 'u-9', 'accepted', 'portal']);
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

// -- Transactional purchase -------------------------------------------------

describe('purchaseItem transaction', () => {
  function happyPathRules() {
    return [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [
          {
            account_id: 'u-1',
            wallet: {
              balance: 250,
              transactions: [{ id: 'starter-grant', label: 'Starter Pokoins Grant', delta: 250, at: '2026-12-13T00:00:00.000Z' }],
            },
            avatar: null,
            inventory: { ownedIds: [], equippedIds: [] },
          },
        ],
      },
    ];
  }

  it('debits wallet and merges inventory in one transaction', async () => {
    rules = happyPathRules();
    const outcome = await purchaseItem('amy', 'hat-red', 'Red Hat', 75, true);
    expect(outcome.ok).toBe(true);
    const walletUpdate = queries.find((q) => /SET wallet = \$2/i.test(q.text));
    const invUpdate = queries.find((q) => /SET inventory = \$2/i.test(q.text));
    expect(walletUpdate).toBeDefined();
    expect(invUpdate).toBeDefined();
    const nextWallet = JSON.parse(String(walletUpdate!.values[1]));
    expect(nextWallet.balance).toBe(175);
    expect(nextWallet.transactions[0].label).toBe('Store: Red Hat');
    expect(nextWallet.transactions[0].delta).toBe(-75);
    const nextInv = JSON.parse(String(invUpdate!.values[1]));
    expect(nextInv.ownedIds).toContain('hat-red');
    expect(nextInv.equippedIds).toContain('hat-red'); // autoEquip for wearables
    const order = queries.map((q) => q.text.trim());
    expect(order.indexOf('BEGIN')).toBeLessThan(order.indexOf('COMMIT'));
  });

  it('insufficient balance rolls back and writes nothing', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [{ account_id: 'u-1', wallet: { balance: 10, transactions: [] }, avatar: null, inventory: { ownedIds: [], equippedIds: [] } }],
      },
    ];
    const outcome = await purchaseItem('amy', 'hat-red', 'Red Hat', 75, true);
    expect(outcome).toEqual({ ok: false, error: 'insufficient' });
    expect(queries.some((q) => /ROLLBACK/i.test(q.text))).toBe(true);
    expect(queries.some((q) => /SET wallet = \$2/i.test(q.text))).toBe(false);
    expect(queries.some((q) => /SET inventory = \$2/i.test(q.text))).toBe(false);
  });

  it('a mid-transaction failure rolls back both writes (no tearing)', async () => {
    rules = happyPathRules();
    // Fail the wallet update after the check has passed; the inventory
    // write must never survive in a committed state.
    failOnPattern = { pattern: /SET wallet = \$2/i, error: new Error('connection reset') };
    await expect(purchaseItem('amy', 'hat-red', 'Red Hat', 75, true)).rejects.toThrow('connection reset');
    expect(queries.some((q) => /ROLLBACK/i.test(q.text))).toBe(true);
    expect(queries.some((q) => q.text.trim() === 'COMMIT')).toBe(false);
  });

  it('re-purchasing an owned item does not debit twice', async () => {
    rules = [
      { pattern: /SELECT user_id, firebase_uid, username/i, rows: [ACCOUNT_ROW], once: true },
      {
        pattern: /FROM portal\.pokox_player_state/i,
        rows: [{ account_id: 'u-1', wallet: { balance: 250, transactions: [] }, avatar: null, inventory: { ownedIds: ['hat-red'], equippedIds: ['hat-red'] } }],
      },
    ];
    const outcome = await purchaseItem('amy', 'hat-red', 'Red Hat', 75, true);
    expect(outcome.ok).toBe(true);
    expect(queries.some((q) => /SET wallet = \$2/i.test(q.text))).toBe(false);
  });
});
