// OD-4 P5 D1 — Ledger adapter unit tests. The pure builders are asserted for
// exact parity with the C++ reference (server/economy: sinks.cpp make_asset_buy,
// ledger.cpp round_ratio, idempotency.cpp asset_buy_key); the write path runs
// against a scripted fake client and asserts whole-transaction validation,
// idem-key duplicate handling, and the balances-cache refresh.
import { describe, expect, it, vi } from 'vitest';

import {
  LedgerDraftError,
  assertPostable,
  buildAssetBuy,
  buildLegacyMint,
  buildStarterGrant,
  developerAccountName,
  playerAccountName,
  postLedgerTransaction,
  reconcileLedger,
  roundRatio,
  splitTax,
} from '@/lib/server/ledger';

// -- Pure builders: C++ parity ----------------------------------------------

describe('splitTax / roundRatio parity with the C++ reference', () => {
  it('rounds half-up symmetrically like ledger.cpp round_ratio', () => {
    expect(roundRatio(150, 85, 100)).toBe(128); // (12750 + 50) / 100
    expect(roundRatio(100, 85, 100)).toBe(85);
    expect(roundRatio(1, 85, 100)).toBe(1); // (85 + 50) / 100 → 1
    expect(roundRatio(0, 85, 100)).toBe(0);
  });

  it('keeps kept + tax == price with the tax taking the remainder', () => {
    for (const price of [1, 5, 75, 100, 149, 150, 1500]) {
      const { kept, tax } = splitTax(price);
      expect(kept + tax).toBe(price);
      // 85% rounded, tax absorbs the remainder — same contract as sinks.cpp.
      expect(kept).toBe(roundRatio(price, 85, 100));
    }
  });

  it('splits 150 as 128 developer / 22 void (mirrors the C++ unit fixture)', () => {
    expect(splitTax(150)).toEqual({ kept: 128, tax: 22 });
  });
});

describe('transaction builders', () => {
  it('buildAssetBuy mirrors make_asset_buy + asset_buy_key exactly', () => {
    const tx = buildAssetBuy({
      playerAccount: playerAccountName('u-1'),
      developerAccount: developerAccountName('PokoX'),
      price: 150,
      orderId: 'o-9',
      itemId: 'builder-hardhat',
      itemName: "Builder's Hardhat",
    });
    expect(tx.txId).toBe('asset_buy:o-9');
    expect(tx.currency).toBe('pokoins');
    expect(tx.rows.map((r) => [r.account, r.delta])).toEqual([
      ['player:u-1', -150],
      ['developer:PokoX', 128],
      ['void', 22],
    ]);
    // The debit row carries the C++ asset_buy_key(order_id) guard.
    expect(tx.rows[0].idemKey).toBe('asset_buy:o-9');
    expect(tx.rows[0].meta).toMatchObject({ item_id: 'builder-hardhat', order_id: 'o-9' });
    expect(assertPostable(tx)).toBeUndefined();
  });

  it('buildStarterGrant mints against system:mint, balanced', () => {
    const tx = buildStarterGrant('u-7');
    expect(tx.rows.map((r) => [r.account, r.delta])).toEqual([
      ['system:mint', -250],
      ['player:u-7', 250],
    ]);
    expect(tx.rows[1].idemKey).toBe('starter_grant:u-7');
    expect(assertPostable(tx)).toBeUndefined();
  });

  it('buildLegacyMint debits system:mint-legacy by exactly the legacy balance', () => {
    const tx = buildLegacyMint('u-7', 300);
    expect(tx.rows.map((r) => [r.account, r.delta])).toEqual([
      ['system:mint-legacy', -300],
      ['player:u-7', 300],
    ]);
    expect(tx.rows[1].idemKey).toBe('mint-legacy:u-7');
    expect(assertPostable(tx)).toBeUndefined();
  });
});

describe('assertPostable (Ledger::post parity, before any row is written)', () => {
  const base = () => buildAssetBuy({
    playerAccount: 'player:u-1', developerAccount: 'developer:d', price: 10, orderId: 'o', itemId: 'x', itemName: 'X',
  });

  it('accepts a balanced keyed transaction', () => {
    expect(() => assertPostable(base())).not.toThrow();
  });

  it('rejects an unbalanced transaction', () => {
    const tx = base();
    tx.rows[0].delta = -9; // now sums to 1
    expect(() => assertPostable(tx)).toThrow(LedgerDraftError);
  });

  it('rejects an empty transaction, a missing tx id and a missing idem key', () => {
    const empty = base();
    empty.rows = [];
    expect(() => assertPostable(empty)).toThrow(LedgerDraftError);
    const noId = base();
    noId.txId = '';
    expect(() => assertPostable(noId)).toThrow(LedgerDraftError);
    const noKey = base();
    noKey.rows[1].idemKey = '';
    expect(() => assertPostable(noKey)).toThrow(LedgerDraftError);
  });

  it('buns can never be posted (GAME-03)', () => {
    const tx = base();
    tx.currency = 'buns' as never;
    expect(() => assertPostable(tx)).toThrow(LedgerDraftError);
  });
});

// -- Write path against a scripted fake client -------------------------------

function fakeClient() {
  const queries: { text: string; values: unknown[] }[] = [];
  return {
    queries,
    query: vi.fn(async (text: string, values?: unknown[]): Promise<{ rows: unknown[]; rowCount: number }> => {
      queries.push({ text, values: values ?? [] });
      return { rows: [], rowCount: 0 };
    }),
  };
}

describe('postLedgerTransaction', () => {
  it('inserts every row with tx-level metadata and refreshes the cache', async () => {
    const client = fakeClient();
    const tx = buildAssetBuy({
      playerAccount: 'player:u-1', developerAccount: 'developer:PokoX', price: 100, orderId: 'o-1', itemId: 'x', itemName: 'X',
    });
    await expect(postLedgerTransaction(client as never, tx)).resolves.toBe('applied');
    expect(client.queries.filter((q) => /INSERT INTO ledger_entries/i.test(q.text))).toHaveLength(3);
    // Balances refreshed for all three touched accounts (player, developer, void — void twice deduped).
    const refreshes = client.queries.filter((q) => /INSERT INTO balances/i.test(q.text));
    expect(refreshes).toHaveLength(3);
    expect(refreshes.map((q) => q.values[0]).sort()).toEqual(['developer:PokoX', 'player:u-1', 'void'].sort());
  });

  it('maps a UNIQUE violation (23505) to duplicate instead of throwing', async () => {
    const client = fakeClient();
    client.query.mockImplementation(async (text: string) => {
      client.queries.push({ text, values: [] });
      if (/INSERT INTO ledger_entries/i.test(text)) {
        throw Object.assign(new Error('duplicate key value violates unique constraint'), { code: '23505' });
      }
      return { rows: [], rowCount: 0 };
    });
    const tx = buildStarterGrant('u-1');
    await expect(postLedgerTransaction(client as never, tx)).resolves.toBe('duplicate');
    // The cache is not refreshed on a duplicate.
    expect(client.queries.some((q) => /INSERT INTO balances/i.test(q.text))).toBe(false);
  });

  it('skips the cache refresh for a negative (system-mint) account', async () => {
    const client = fakeClient();
    client.query.mockImplementation(async (text: string, values?: unknown[]) => {
      client.queries.push({ text, values: values ?? [] });
      if (/COALESCE\(SUM\(delta\), 0\)::text/i.test(text) && values?.[0] === 'system:mint') {
        return { rows: [{ balance: '-250' }], rowCount: 1 };
      }
      return { rows: [], rowCount: 0 };
    });
    const tx = buildStarterGrant('u-1'); // system:mint −250, player +250
    await expect(postLedgerTransaction(client as never, tx)).resolves.toBe('applied');
    const refreshes = client.queries.filter((q) => /INSERT INTO balances/i.test(q.text));
    expect(refreshes.map((q) => q.values[0])).toEqual(['player:u-1']); // mint never cached
  });

  it('rejects an unbalanced draft before any query runs', async () => {
    const client = fakeClient();
    const tx = buildStarterGrant('u-1');
    tx.rows[1].delta = 999;
    await expect(postLedgerTransaction(client as never, tx)).rejects.toThrow(LedgerDraftError);
    expect(client.queries).toHaveLength(0);
  });
});

describe('reconcileLedger', () => {
  it('reports per-tx violations, cache mismatches and the ledger total', async () => {
    const pool = {
      query: vi.fn(async (text: string) => {
        if (/GROUP BY tx_id/i.test(text)) return { rows: [{ tx_id: 'bad-tx' }], rowCount: 1 };
        if (/FROM balances b/i.test(text)) return { rows: [{ account: 'player:u-2' }], rowCount: 1 };
        return { rows: [{ t: '-5' }], rowCount: 1 };
      }),
    };
    const report = await reconcileLedger(pool as never);
    expect(report).toEqual({
      perTxViolations: ['bad-tx'],
      cacheMismatches: ['player:u-2'],
      total: -5,
    });
  });
});
