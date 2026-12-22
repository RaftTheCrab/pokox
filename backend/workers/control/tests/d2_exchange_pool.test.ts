// OD-5 D2 — hermetic proof for the exchange-path changes: the preflight gate
// collapses from four sequential pool checkouts to two (account resolution,
// then the three gates in one query) with every refusal reason identical, and
// the exchange pool's max reads POKOX_PG_POOL_MAX with today's posture when
// the variable is unset (2). Dependency-free (node --test); the DB-backed
// contract that trades through the real routes lives in od4_exchange_db.test.ts.
import assert from 'node:assert/strict';
import test from 'node:test';

import { ExchangeStore, type ExchangeSql } from '../src/exchange/exchange-store.ts';
import { pgPoolMax } from '../src/server.ts';

/** Counts pool checkouts and answers the two preflight queries from a script. */
function countingSql(script: (queryIndex: number, text: string) => Record<string, unknown>[]): {
  sql: ExchangeSql;
  count(): number;
} {
  let queries = 0;
  const sql: ExchangeSql = {
    async query(text) {
      return { rows: script(queries++, text) };
    },
    async transaction(fn) {
      return fn(sql);
    },
  };
  return { sql, count: () => queries };
}

test('pool max: POKOX_PG_POOL_MAX unset keeps the posture at 2', () => {
  // Unset or empty is byte-for-byte the pre-D2 behavior.
  assert.equal(pgPoolMax(undefined), 2);
  assert.equal(pgPoolMax(''), 2);
  assert.equal(pgPoolMax('2'), 2);
  // A deployment opts into a wider pool explicitly.
  assert.equal(pgPoolMax('1'), 1);
  assert.equal(pgPoolMax('8'), 8);
  assert.equal(pgPoolMax('64'), 64);
  // Anything else is not a pool size: fall back to 2.
  assert.equal(pgPoolMax('0'), 2);
  assert.equal(pgPoolMax('-3'), 2);
  assert.equal(pgPoolMax('2.5'), 2);
  assert.equal(pgPoolMax('abc'), 2);
});

test('preflight: unknown account refuses after the single account checkout', async () => {
  const harness = countingSql(() => []);
  const store = new ExchangeStore(harness.sql);
  const res = await store.preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(res.ok, false);
  assert.equal(res.ok === false && res.error, 'unknown_account');
  assert.equal(harness.count(), 1);
});

test('preflight: an admitted caller costs two pool checkouts, not four', async () => {
  const harness = countingSql((i) =>
    i === 0
      ? [{ user_id: 'u1' }]
      : [{ age_tier: 'adult_18_plus', trust_level: 2, device_ids: ['dev'], daily_tx_count: '999' }],
  );
  const store = new ExchangeStore(harness.sql);
  const res = await store.preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(res.ok, true);
  assert.equal(harness.count(), 2);
});

test('preflight: every gate still refuses with its exact machine reason', async () => {
  const accountRow = [{ user_id: 'u1' }];
  const gateRow = (over: Partial<{ age_tier: string | null; trust_level: number; device_ids: string[] | null; daily_tx_count: string }>) => [
    { age_tier: 'adult_18_plus', trust_level: 2, device_ids: ['dev'], daily_tx_count: '0', ...over },
  ];

  // Age tier: no legal row (LEFT JOIN miss) refuses exactly as the standalone
  // lookup did.
  const teen = countingSql((i) => (i === 0 ? accountRow : gateRow({ age_tier: 'teen_13_17' })));
  const teenRes = await new ExchangeStore(teen.sql).preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(teenRes.ok === false && teenRes.error, 'age_restricted');
  assert.equal(teen.count(), 2);

  // Device trust: fail-closed on trust level or a foreign fingerprint.
  const untrusted = countingSql((i) => (i === 0 ? accountRow : gateRow({ trust_level: 1 })));
  const untrustedRes = await new ExchangeStore(untrusted.sql).preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(untrustedRes.ok === false && untrustedRes.error, 'device_trust_required');
  assert.equal(untrusted.count(), 2);

  const foreignDevice = countingSql((i) => (i === 0 ? accountRow : gateRow({ device_ids: ['other'] })));
  const foreignRes = await new ExchangeStore(foreignDevice.sql).preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(foreignRes.ok === false && foreignRes.error, 'device_trust_required');
  assert.equal(foreignDevice.count(), 2);

  // Velocity: 1,000 distinct ledger transactions today refuses; 999 admits.
  const atLimit = countingSql((i) => (i === 0 ? accountRow : gateRow({ daily_tx_count: '1000' })));
  const atLimitRes = await new ExchangeStore(atLimit.sql).preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(atLimitRes.ok === false && atLimitRes.error, 'daily_tx_limit');
  assert.equal(atLimit.count(), 2);

  const underLimit = countingSql((i) => (i === 0 ? accountRow : gateRow({ daily_tx_count: '999' })));
  const underLimitRes = await new ExchangeStore(underLimit.sql).preflightTrade({ firebaseSub: 'fb-x', deviceFingerprint: 'dev' });
  assert.equal(underLimitRes.ok, true);
  assert.equal(underLimit.count(), 2);
});
