// D1 (OD-5) — the per-call dead-slot UPDATE left POST /v1/matchmake; a
// periodic sweeper in createControlPlaneServer owns the 'dead' transition.
//
// Consumer confirmation (committed per the spec's third acceptance
// criterion). Tree-wide grep at the time of this change, excluding the
// sweep itself, the register validation vocabulary, and tests:
//
//   grep -rn "'dead'" backend/workers/control/src frontend/src \
//     --include='*.ts' --include='*.tsx'
//
// Every hit is one of:
//   - server.ts SLOT_STATES: the register route's state vocabulary, which
//     only VALIDATES what a host may advertise — it never reads 'dead'.
//   - server.ts sweepDeadSlots: the sweeper's own UPDATE — the sole writer.
//   - server.ts matchmake SELECT: selects `state = 'ready'` — it filters
//     'dead' out, it does not consume it.
// Nothing else in the tree reads slot_registry.state, so between sweeps no
// code path consumes 'dead' — and nothing consumes a stale 'ready' row
// either, because every reader carries the (now - heartbeat_at) <= 60 TTL
// filter. The deferred window is observationally inert.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { DatabaseSync } from 'node:sqlite';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer, sweepDeadSlots } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { makeFirebaseToken, stubGoogleCerts } from './support/firebase_test_tokens.ts';

const SCHEMA_DIR = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');

/** One booted server on a controllable clock; awaits listen, returns fetch helpers. */
async function boot(opts: { nowMs: () => number; deadSlotSweepMs?: number }) {
  const restoreCerts = stubGoogleCerts();
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-d1-'));
  const ticketSecret = 'd1_test_secret';
  const serviceHeaders = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: SCHEMA_DIR,
    ticketSecret,
    now: opts.nowMs,
    ...(opts.deadSlotSweepMs !== undefined ? { deadSlotSweepMs: opts.deadSlotSweepMs } : {}),
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;
  const teardown = () => {
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  };
  return { baseUrl, db, serviceHeaders, teardown };
}

/** D1: publish verifies the stored chunk, so tests PUT their bytes first. */
async function publishGame(baseUrl: string, serviceHeaders: Record<string, string>, gameId: string, word: string): Promise<void> {
  const bytes = `PKX_D1_${gameId}`;
  const cid = createHash('sha256').update(bytes).digest('hex');
  const put = await fetch(`${baseUrl}/v1/chunks/${cid}`, { method: 'PUT', headers: serviceHeaders, body: bytes });
  assert.equal(put.status, 201);
  const pub = await fetch(`${baseUrl}/v1/publish`, {
    method: 'POST',
    headers: serviceHeaders,
    body: JSON.stringify({ game_id: gameId, developer_id: 'd1', word, manifest_cid: cid, pkb_hash: 'h' }),
  });
  assert.equal(pub.status, 201);
}

async function registerSlot(baseUrl: string, serviceHeaders: Record<string, string>, slotId: string, gameId: string): Promise<void> {
  const reg = await fetch(`${baseUrl}/v1/slots/register`, {
    method: 'POST',
    headers: serviceHeaders,
    body: JSON.stringify({ slot_id: slotId, game_id: gameId, ccu: 0, state: 'ready' }),
  });
  assert.equal(reg.status, 200);
}

async function matchmake(baseUrl: string, gameId: string): Promise<Response> {
  return fetch(`${baseUrl}/v1/matchmake`, {
    method: 'POST',
    headers: {
      'content-type': 'application/json',
      authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-d1-uid' })}`,
    },
    body: JSON.stringify({ game_id: gameId, word_key: 'aa'.repeat(16) }),
  });
}

/**
 * Count every SQLite write statement the server executes through this db.
 * The matchmake handler builds statements per request via db.prepare, so a
 * prepare-time hook on write-shaped SQL with a run-counting proxy sees
 * exactly what the 503 path touches.
 */
function hookSqliteWrites(db: DatabaseSync): { writes: number; statements: string[] } {
  const counter = { writes: 0, statements: [] as string[] };
  const origPrepare = db.prepare.bind(db);
  const prepare = ((sql: string) => {
    const stmt = origPrepare(sql);
    if (!/^\s*(UPDATE|INSERT|DELETE|REPLACE)\b/i.test(sql)) return stmt;
    return new Proxy(stmt, {
      get(target, prop) {
        if (prop === 'run') {
          return (...args: unknown[]) => {
            counter.writes += 1;
            counter.statements.push(sql);
            return target.run(...(args as Parameters<typeof target.run>));
          };
        }
        const value = Reflect.get(target, prop) as unknown;
        return typeof value === 'function' ? (value as (...a: unknown[]) => unknown).bind(target) : value;
      },
    });
  }) as DatabaseSync['prepare'];
  db.prepare = prepare;
  return counter;
}

test('the 503 no_ready_slot matchmake path performs zero SQLite writes', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, db, serviceHeaders, teardown } = await boot({ nowMs: () => now });
  try {
    await publishGame(baseUrl, serviceHeaders, 'd1-zero-writes', 'ZeroWrite');
    await registerSlot(baseUrl, serviceHeaders, 'slot_zero', 'd1-zero-writes');

    const writes = hookSqliteWrites(db);

    now += 61_000; // past the 60 s heartbeat TTL
    const mm = await matchmake(baseUrl, 'd1-zero-writes');
    assert.equal(mm.status, 503);
    assert.deepEqual(await mm.json(), { error: 'no_ready_slot' });

    assert.equal(writes.writes, 0, `expected zero SQLite writes on the 503 path, got ${writes.writes}: ${writes.statements.join('; ')}`);

    // Positive control: the same hook must observe a real write, so the
    // zero above means zero and not a hook that sees nothing.
    await registerSlot(baseUrl, serviceHeaders, 'slot_zero_ctrl', 'd1-zero-writes');
    assert.ok(writes.writes > 0, 'the write hook must observe real writes (positive control)');
  } finally {
    teardown();
  }
});

test('an expired slot is unselectable immediately and dead after one sweep, with no selectable window', async () => {
  let now = 1_000_000_000_000;
  // An interval far beyond the test's lifetime: the deferral is fully
  // deterministic and the 'dead' transition comes only from the explicit
  // sweepDeadSlots call below.
  const { baseUrl, db, serviceHeaders, teardown } = await boot({ nowMs: () => now, deadSlotSweepMs: 3_600_000 });
  try {
    await publishGame(baseUrl, serviceHeaders, 'd1-deferred', 'DeferredKey');
    await registerSlot(baseUrl, serviceHeaders, 'slot_deferred', 'd1-deferred');

    now += 61_000; // past the 60 s heartbeat TTL, before any sweep
    const nowSec = Math.floor(now / 1000);

    // Immediate: matchmake refuses (503), and a second reader running the
    // matchmake SELECT's exact predicate selects nothing — the slot is
    // unselectable while still state='ready'. This is the no-window proof:
    // every reader carries the TTL filter, so the deferred state cannot be
    // observed as selectable by anyone.
    const mm = await matchmake(baseUrl, 'd1-deferred');
    assert.equal(mm.status, 503);
    const selected = db
      .prepare(
        `SELECT slot_id FROM slot_registry
         WHERE game_id = ? AND state = 'ready' AND ccu < max_ccu AND (? - heartbeat_at) <= 60`,
      )
      .get('d1-deferred', nowSec);
    assert.equal(selected, undefined, 'an expired-but-unswept slot must be unselectable immediately');
    const row = db.prepare('SELECT state FROM slot_registry WHERE slot_id = ?').get('slot_deferred') as { state: string };
    assert.equal(row.state, 'ready', 'deferral: the row stays ready until the sweep runs');

    // One sweep later: dead — and still unselectable.
    assert.equal(sweepDeadSlots(db, nowSec), 1);
    const swept = db.prepare('SELECT state FROM slot_registry WHERE slot_id = ?').get('slot_deferred') as { state: string };
    assert.equal(swept.state, 'dead', 'the sweep must transition the expired slot to dead');
    const mmAfter = await matchmake(baseUrl, 'd1-deferred');
    assert.equal(mmAfter.status, 503);
  } finally {
    teardown();
  }
});

test('the periodic sweeper flips an expired slot dead with no matchmake call', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, db, serviceHeaders, teardown } = await boot({ nowMs: () => now, deadSlotSweepMs: 50 });
  try {
    await publishGame(baseUrl, serviceHeaders, 'd1-sweeper', 'SweeperKey');
    await registerSlot(baseUrl, serviceHeaders, 'slot_swept', 'd1-sweeper');

    now += 61_000; // the fake clock is already past the TTL when the timer fires

    // No matchmake, no manual sweep: one real sweep interval, then poll.
    const deadline = Date.now() + 2_000;
    let state = '';
    while (Date.now() < deadline) {
      state = (db.prepare('SELECT state FROM slot_registry WHERE slot_id = ?').get('slot_swept') as { state: string }).state;
      if (state === 'dead') break;
      await new Promise((r) => setTimeout(r, 20));
    }
    assert.equal(state, 'dead', 'the interval sweeper must mark the expired slot dead on its own');
  } finally {
    teardown();
  }
});
