// OD-5 D4 (T-2) — the Valkey-backed rate store, probed for real.
//
// Row 11 (d5_pentest_wave.test.ts:548) records that a restarted control
// plane forgets tripped tiers with the in-memory store. This suite is the
// flipped probe: the same trip, a NEW store instance over the same Valkey
// (the "restart"), and the tier STAYS tripped. The window expiry is proven
// on schedule with an injected clock rather than a wall-clock sleep.
//
// Self-skips without POKOX_VALKEY_URI, so a bare `node --test` stays
// hermetic; the CI node-portal job provides the redis service container
// (same pattern as its Postgres one).
//
// Fail-closed is probed against a real closed port — no connection, no
// queueing — asserting the deny carries the same Retry-After shape a tripped
// tier produces and that the warning stays bounded under a flood.
import assert from 'node:assert/strict';
import test from 'node:test';
import { ValkeyRateLimitStore } from '../../../storage/valkey/ratelimit/valkey-rate-limit-store.ts';

const URI =
  process.env.POKOX_VALKEY_URI ||
  process.env.AIVEN_1_VALKEY_URI ||
  process.env.AIVEN_2_VALKEY_URI ||
  process.env.AIVEN_3_VALKEY_URI ||
  '';

/** A connected client against the CI/service redis, namespaced per test. */
async function connect(uri: string) {
  const { createClient } = await import('redis');
  const client = createClient({ url: uri });
  await client.connect();
  return client;
}

test('row 11 flipped: a tripped tier stays tripped across a store restart', { skip: !URI && 'POKOX_VALKEY_URI is not set' }, async () => {
  const client = await connect(URI);
  const t0 = 1_700_000_000_000;
  const prefix = `test:row11:${Math.floor(Math.random() * 1e9)}:`;
  try {
    const store = new ValkeyRateLimitStore({ client, keyPrefix: prefix });
    for (let i = 0; i < 30; ++i) {
      const decision = await store.hit('economy', 'service', t0 + i);
      assert.ok(decision.allowed, `hit ${i} should be admitted`);
    }
    const tripped = await store.hit('economy', 'service', t0 + 30);
    assert.equal(tripped.allowed, false);
    assert.ok(tripped.retryAfterSec >= 1, 'a tripped tier carries Retry-After');

    // The "restart": a fresh process means a fresh store INSTANCE — but the
    // window lives in Valkey, so the quota does not reset with it.
    const restarted = new ValkeyRateLimitStore({ client, keyPrefix: prefix });
    const after = await restarted.hit('economy', 'service', t0 + 31);
    assert.equal(after.allowed, false, 'counters survive a restart');
    assert.equal(after.retryAfterSec, tripped.retryAfterSec, 'same Retry-After semantics after the restart');
  } finally {
    await client.quit();
  }
});

test('the window expires on schedule (injected clock, no sleeps)', { skip: !URI && 'POKOX_VALKEY_URI is not set' }, async () => {
  const client = await connect(URI);
  const t0 = 1_700_000_000_000;
  const prefix = `test:expiry:${Math.floor(Math.random() * 1e9)}:`;
  try {
    const store = new ValkeyRateLimitStore({ client, keyPrefix: prefix });
    for (let i = 0; i < 30; ++i) assert.ok((await store.hit('economy', 'service', t0 + i)).allowed);
    assert.equal((await store.hit('economy', 'service', t0 + 30)).allowed, false);

    // Still inside the window: denied.
    assert.equal((await store.hit('economy', 'service', t0 + 59_000)).allowed, false);
    // The first admitted hit leaves the window at t0 + 60_000: admitted.
    const recovered = await store.hit('economy', 'service', t0 + 60_001);
    assert.ok(recovered.allowed, 'the window expires on schedule');
    assert.equal(recovered.retryAfterSec, 0);
  } finally {
    await client.quit();
  }
});

test('hits in the same millisecond count individually', { skip: !URI && 'POKOX_VALKEY_URI is not set' }, async () => {
  const client = await connect(URI);
  const t0 = 1_700_000_000_000;
  const prefix = `test:samems:${Math.floor(Math.random() * 1e9)}:`;
  try {
    const store = new ValkeyRateLimitStore({ client, keyPrefix: prefix });
    // 30 admissions at the SAME ms — sorted-set members must be unique per
    // hit or ZADD collapses them and the tier never trips.
    for (let i = 0; i < 30; ++i) {
      assert.ok((await store.hit('economy', 'service', t0)).allowed, `same-ms hit ${i} admitted`);
    }
    assert.equal((await store.hit('economy', 'service', t0)).allowed, false);
  } finally {
    await client.quit();
  }
});

test('fail-closed: an unreachable Valkey denies with tripped-tier semantics and a bounded warning', { skip: !URI && 'POKOX_VALKEY_URI is not set' }, async () => {
  // A port with nothing listening: connect() fails, and every command after
  // it is rejected immediately (disableOfflineQueue). The real-closed-port
  // probe is the point — a fake that "throws" would prove nothing about the
  // client's actual offline behavior.
  const { createClient } = await import('redis');
  const dead = createClient({ url: 'redis://127.0.0.1:1', disableOfflineQueue: true, socketTimeout: 500, connectTimeout: 500 });
  let warnings = 0;
  const store = new ValkeyRateLimitStore({
    client: dead as never,
    keyPrefix: 'test:dead:',
    onError: () => {
      warnings += 1;
    },
  });
  try {
    for (let i = 0; i < 50; ++i) {
      const decision = await store.hit('economy', 'service', 1_700_000_000_000 + i);
      assert.equal(decision.allowed, false, 'a store that cannot answer admits nothing');
      assert.ok(decision.retryAfterSec >= 1, 'deny carries Retry-After like a tripped tier');
    }
    // Bounded: one warning per bucket per interval, not one per hit. 50
    // hits on one bucket must not produce 50 warnings.
    assert.ok(warnings <= 2, `warnings stay bounded under a flood (got ${warnings})`);
    assert.ok(warnings >= 1, 'the failure is logged, never silent');
  } finally {
    try {
      await dead.quit();
    } catch {
      // never connected — nothing to quit
    }
  }
});

test('unconnected client: hit() denies, does not hang', { skip: !URI && 'POKOX_VALKEY_URI is not set' }, async () => {
  // The server boots fine while the client never connected (the entrypoint
  // catches connect failure, but a wired-but-disconnected client must still
  // deny, not queue). disableOfflineQueue is what makes this immediate.
  const { createClient } = await import('redis');
  const client = createClient({ url: URI, disableOfflineQueue: true });
  let warnings = 0;
  const store = new ValkeyRateLimitStore({ client: client as never, keyPrefix: 'test:unconnected:', onError: () => (warnings += 1) });
  const decision = await store.hit('match', 'service', 1_700_000_000_000);
  assert.equal(decision.allowed, false);
  assert.ok(decision.retryAfterSec >= 1);
  assert.ok(warnings >= 1);
  try {
    await client.quit();
  } catch {
    // never connected — nothing to quit
  }
});

test('atomic Lua path: allows, denies with Retry-After, and fails closed on errors (hermetic)', async () => {
  const calls: Array<{ keys: string[]; arguments: string[] }> = [];
  let mode: 'allow' | 'deny' | 'bad' | 'throw' = 'allow';
  const fakeClient = {
    multi() {
      throw new Error('multi() must not be called when eval() is available');
    },
    async eval(_script: string, opts: { keys: string[]; arguments: string[] }) {
      calls.push(opts);
      if (mode === 'allow') return [1, '0'];
      if (mode === 'deny') return [0, String(1_700_000_000_000)];
      if (mode === 'bad') return 'not-an-array';
      throw new Error('redis down');
    },
    async quit() {},
  };
  let warnings = 0;
  const store = new ValkeyRateLimitStore({
    client: fakeClient,
    keyPrefix: 'test:lua:',
    onError: () => {
      warnings += 1;
    },
  });

  const ok = await store.hit('economy', 'alice', 1_700_000_010_000);
  assert.deepEqual(ok, { allowed: true, retryAfterSec: 0 });
  assert.equal(calls.length, 1);
  assert.equal(calls[0].keys[0], 'test:lua:economy:alice');

  mode = 'deny';
  const denied = await store.hit('economy', 'alice', 1_700_000_010_000);
  assert.deepEqual(denied, { allowed: false, retryAfterSec: 50 });

  mode = 'bad';
  assert.equal((await store.hit('economy', 'alice', 1_700_000_010_000)).allowed, false);
  mode = 'throw';
  assert.equal((await store.hit('economy', 'alice', 1_700_000_010_000)).allowed, false);
  assert.ok(warnings >= 1);
});
