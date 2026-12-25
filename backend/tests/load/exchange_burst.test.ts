// P6 D2 — the exchange burst: 100 concurrent traders through the real gate
// chain (firebase auth → rate tier → preflightTrade's four sequential
// Postgres round trips → the SERIALIZABLE order transaction) with ledger
// conservation asserted DURING the burst, not only after — a monitor samples
// `GROUP BY tx_id HAVING SUM(delta) <> 0` every 250 ms while trades are in
// flight, so a broken invariant cannot hide between two reconciliations.
//
// Extends the od4_exchange_db pattern (real routes, seeded Postgres,
// reconcile()) to fleet scale. Self-skips without POKOX_PG_URI; the CI
// node-portal job provides the service DB.
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { createRequire } from 'node:module';
import test from 'node:test';
import { createControlPlaneServer, type ControlPlaneConfig } from '../../workers/control/src/server.ts';
import { deriveServiceToken } from '../../workers/control/src/auth.ts';
import { pgExchangeSql } from '../../workers/control/src/exchange/exchange-store.ts';
import { makeFirebaseToken, stubGoogleCerts } from '../../workers/control/tests/support/firebase_test_tokens.ts';

const DB_URI =
  process.env.POKOX_PG_URI ||
  process.env.AIVEN_1_PG_URI ||
  process.env.AIVEN_2_PG_URI ||
  process.env.AIVEN_3_PG_URI ||
  '';

const p = (samples: number[], q: number): number =>
  samples.length === 0 ? -1 : samples.slice().sort((a, b) => a - b)[Math.floor(q * (samples.length - 1))];

test('Exchange burst: 100 concurrent traders, conservation asserted during load', { skip: !DB_URI && 'POKOX_PG_URI is not set' }, async () => {
  const restoreCerts = stubGoogleCerts();
  // Hoisted so the finally can always tear down: an open listener or pool
  // keeps the event loop alive past a failed assertion.
  let server: ReturnType<typeof createControlPlaneServer>['server'] | undefined;
  let db: ReturnType<typeof createControlPlaneServer>['db'] | undefined;
  // pg resolves from the control-plane package's node_modules — this test
  // lives outside it, so plain ESM resolution would not find the package.
  const requireFromControlPlane = createRequire(resolve(process.cwd(), 'backend/workers/control/package.json'));
  const pg = requireFromControlPlane('pg') as typeof import('pg');
  // The seeding pool is wider than the served pool so the burst's latency
  // profile measures the routes' own max:2 queueing, not the seeds'.
  const seedPool = new pg.Pool({
    connectionString: DB_URI,
    ssl: /localhost|127\.0\.0\.1/.test(DB_URI) ? undefined : { rejectUnauthorized: false },
    max: 10,
  });

  // The identity tables the exchange resolves accounts against (pokox_accounts
  // and its migrations), mirroring the od4 bookkeeping. The backend/portal
  // migrations themselves are applied by the CI job before this suite runs.
  for (const file of ['0001_accounts.sql', '0002_friends.sql']) {
    await seedPool.query(readFileSync(resolve(process.cwd(), 'server/identity/migrations', file), 'utf8'));
  }

  const runId = randomBytes(4).toString('hex');
  const TRADERS = 100;
  const gameSlug = `burst-${runId}`;

  // -- Seeding ---------------------------------------------------------------
  const owner = await seedPool.query<{ id: string }>(
    `INSERT INTO users (handle) VALUES ($1) RETURNING id`,
    [`owner-${runId}`],
  );
  await seedPool.query(`INSERT INTO games (slug, owner_id, title) VALUES ($1, $2, 'Burst fixture')`, [
    gameSlug,
    Number(owner.rows[0].id),
  ]);
  // The float: every share in circulation is issued here once — the position
  // cap is 5% of issued, so without this the cap would be smaller than a
  // trader's own holding (the od4 seeding pattern).
  await seedPool.query(
    `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
     SELECT $3, g.id, 'float:' || g.slug, $2, 1, $3 FROM games g WHERE g.slug = $1`,
    [gameSlug, 10_000_000, `seed:float:${runId}`],
  );
  for (let i = 0; i < TRADERS; ++i) {
    const uid = `u-${runId}-${i}`;
    const firebaseUid = `fb-${runId}-${i}`;
    const account = `player:${uid}`;
    await seedPool.query(
      `INSERT INTO pokox_accounts (user_id, firebase_uid, trust_level, device_ids) VALUES ($1, $2, 2, $3)`,
      [uid, firebaseUid, ['dev-fingerprint']],
    );
    const usersRow = await seedPool.query<{ id: string }>(
      `INSERT INTO users (handle) VALUES ($1) RETURNING id`,
      [uid],
    );
    await seedPool.query(
      `INSERT INTO user_legal_state (user_id, age_tier, tos_version, tos_accepted_at, privacy_version, privacy_accepted_at)
       VALUES ($1, 'adult_18_plus', 'v1', now(), 'v1', now())`,
      [Number(usersRow.rows[0].id)],
    );
    const txId = `seed:burst:${uid}`;
    await seedPool.query(
      `INSERT INTO ledger_entries (tx_id, account, account_type, delta, idem_key, meta)
       VALUES ($1, 'system:mint', 'system', -50_000, $2, '{}'), ($1, $3, 'player', 50_000, $4, '{}')`,
      [txId, `${txId}:mint`, account, txId],
    );
    await seedPool.query(
      `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
       SELECT $1, g.id, $2, 100, 1, $3 FROM games g WHERE g.slug = $4`,
      [txId, account, txId, gameSlug],
    );
  }

  // The raw seed rows bypass the adapter, so refresh the balances cache the
  // same way the adapter's refreshBalances would — the post-burst cache
  // reconciliation then checks the routes' own refreshes against an honest
  // baseline (the od4 pattern).
  await seedPool.query(
    `INSERT INTO balances (account, balance, updated_at)
      SELECT account, total, now()
        FROM (SELECT account, SUM(delta) AS total
                FROM ledger_entries
               WHERE account_type <> 'system'
               GROUP BY account) s
       WHERE s.total >= 0
      ON CONFLICT (account) DO UPDATE SET balance = EXCLUDED.balance, updated_at = now()`,
  );

  // -- Boot the real control plane with the exchange wired -------------------
  const ticketSecret = `burst_secret_${runId}`;
  const servedPool = new pg.Pool({
    connectionString: DB_URI,
    ssl: /localhost|127\.0\.0\.1/.test(DB_URI) ? undefined : { rejectUnauthorized: false },
    max: 2, // the routes' own production posture (server.ts pool max: 2)
  });
  const cfg: ControlPlaneConfig = {
    dbPath: ':memory:',
    r2Dir: `/tmp/poko-burst-${runId}/r2`,
    d1SchemaDir: resolve(process.cwd(), 'backend/storage/d1/schema'),
    ticketSecret,
    exchange: { sql: pgExchangeSql(servedPool) },
  };
  const booted = createControlPlaneServer(cfg);
  server = booted.server;
  db = booted.db;
  await new Promise<void>((r) => server.listen(0, '127.0.0.1', r));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const base = `http://127.0.0.1:${addr.port}`;

  // -- Live conservation monitor ----------------------------------------------
  const violations: Array<{ at: number; txIds: string[]; total: string }> = [];
  const monitor = setInterval(async () => {
    try {
      const bad = await servedPool.query(
        `SELECT tx_id FROM ledger_entries GROUP BY tx_id HAVING SUM(delta) <> 0`,
      );
      if (bad.rows.length > 0) violations.push({ at: Date.now(), txIds: bad.rows.map((r) => String(r.tx_id)), total: `${bad.rows.length}` });
      const total = await servedPool.query(`SELECT COALESCE(SUM(delta), 0)::text AS t FROM ledger_entries`);
      if (Number((total.rows[0] as { t: string }).t) !== 0) {
        violations.push({ at: Date.now(), txIds: ['<whole-ledger>'], total: (total.rows[0] as { t: string }).t });
      }
    } catch (err) {
      // A monitor error must not pass silently: count it as a violation —
      // the assertions below turn it into a failure with the error attached.
      violations.push({ at: Date.now(), txIds: [`<monitor-error: ${String(err)}>`], total: '' });
    }
  }, 250);

  // -- The burst ---------------------------------------------------------------
  const traderHeaders = (i: number): Record<string, string> => ({
    'content-type': 'application/json',
    authorization: `Bearer ${makeFirebaseToken({ sub: `fb-${runId}-${i}` })}`,
    'x-pokox-device': 'dev-fingerprint',
  });
  const post = async (path: string, headers: Record<string, string>, body: unknown) => {
    const res = await fetch(`${base}${path}`, { method: 'POST', headers, body: JSON.stringify(body) });
    let json: Record<string, unknown> = {};
    try {
      json = (await res.json()) as Record<string, unknown>;
    } catch {
      // non-JSON refusals surface through the status below
    }
    return { status: res.status, json };
  };

  const listMs: number[] = [];
  const fillMs: number[] = [];
  const cancelMs: number[] = [];
  let s5xx = 0;
  const listings: Array<{ listingId: string; seller: number }> = [];

  const t0 = performance.now();
  try {
    // Wave 1: every even trader lists TWICE (100 open listings, 50 callers),
    // so waves 2 and 3 both carry load: 50 fills and 50 still-open listings
    // for the cancel wave. A 409 here is the mapped serialization failure
    // the bounded store retry could not absorb at 50-way concurrency — the
    // refused listing posted nothing, so retrying mints a fresh one honestly.
    const evens = Array.from({ length: TRADERS / 2 }, (_, k) => k * 2);
    const listOnce = async (i: number, tag: string) => {
      for (let attempt = 0; attempt < 5; ++attempt) {
        const t = performance.now();
        const r = await post('/v1/exchange/list', traderHeaders(i), {
          game: gameSlug,
          count: 1,
          price_per_share: 2,
        });
        listMs.push(performance.now() - t);
        if (r.status === 201) return r;
        if (r.status !== 409) {
          if (r.status >= 500) ++s5xx;
          return r;
        }
      }
      return { status: 0, json: {}, tag };
    };
    const listResults = await Promise.all(
      evens.flatMap((i) => [listOnce(i, `a`), listOnce(i, `b`)]),
    );
    let listed = 0;
    for (const [k, r] of listResults.entries()) {
      assert.equal(r.status, 201, `listing ${k} created (got ${JSON.stringify(r.json)})`);
      const seller = evens[Math.floor(k / 2)];
      listings.push({ listingId: String(r.json.listing_id), seller });
      ++listed;
    }

    // Wave 2: every odd trader fills a listing, concurrently, retrying over
    // the shared book when another trader won the same listing (404/409).
    const odds = Array.from({ length: TRADERS / 2 }, (_, k) => k * 2 + 1);
    let next = 0;
    const fillResults = await Promise.all(
      odds.map(async (i) => {
        for (let attempt = 0; attempt < 20; ++attempt) {
          const idx = next++;
          if (idx >= listings.length) return { status: 0, json: {}, gaveUp: true };
          const t = performance.now();
          const r = await post('/v1/exchange/fill', traderHeaders(i), {
            listing_id: listings[idx].listingId,
            order_id: `o-${runId}-${i}`,
          });
          fillMs.push(performance.now() - t);
          if (r.status === 200) return r;
          if (r.status === 404 || r.status === 409) continue; // another trader won it
          if (r.status >= 500) ++s5xx;
          return r;
        }
        return { status: 0, json: {}, gaveUp: true };
      }),
    );
    const filled = fillResults.filter((r) => r.status === 200).length;
    assert.equal(filled, odds.length, 'every odd trader fills exactly one listing');

    // Wave 3: cancel up to 25 of the still-open listings, concurrently.
    const filledIds = new Set(
      fillResults.filter((r) => r.status === 200).map((r) => String((r.json as Record<string, unknown>).listing_id ?? '')),
    );
    const open = listings.filter((l) => !filledIds.has(l.listingId)).slice(0, 25);
    await Promise.all(
      open.map(async (l) => {
        const t = performance.now();
        const r = await post('/v1/exchange/cancel', traderHeaders(l.seller), { listing_id: l.listingId });
        cancelMs.push(performance.now() - t);
        if (r.status >= 500) ++s5xx;
        assert.equal(r.status, 200, `seller ${l.seller} cancels their open listing`);
      }),
    );

    const wallSec = (performance.now() - t0) / 1000;

    // -- The numbers -------------------------------------------------------------
    const report = (name: string, samples: number[]): void => {
      if (samples.length === 0) return;
      console.log(
        `BURST ${name} n=${samples.length} p50=${p(samples, 0.5).toFixed(1)}ms p95=${p(samples, 0.95).toFixed(1)}ms` +
          ` p99=${p(samples, 0.99).toFixed(1)}ms`,
      );
    };
    report('list', listMs);
    report('fill', fillMs);
    report('cancel', cancelMs);
    console.log(
      `BURST traders=${TRADERS} listed=${listed} filled=${filled} canceled=${open.length}` +
        ` wall_s=${wallSec.toFixed(1)} ops_per_sec=${((listed + filled + open.length) / wallSec).toFixed(1)} 5xx=${s5xx}`,
    );

    assert.equal(s5xx, 0, 'no 5xx under the burst');

    // Let one last monitor pass land, then stop it and judge what it saw.
    await new Promise((r) => setTimeout(r, 300));
    clearInterval(monitor);
    assert.deepEqual(
      violations,
      [],
      `ledger conservation must hold DURING the burst (monitor saw ${JSON.stringify(violations)})`,
    );

    // The after-the-fact reconciliation on the seeding pool: per-tx zero sums,
    // whole-ledger zero sum, and the served balances cache agreeing.
    const bad = await seedPool.query(`SELECT tx_id FROM ledger_entries GROUP BY tx_id HAVING SUM(delta) <> 0`);
    assert.deepEqual(bad.rows, [], 'every tx sums to zero after the burst');
    const total = await seedPool.query(`SELECT COALESCE(SUM(delta), 0)::text AS t FROM ledger_entries`);
    assert.equal(Number((total.rows[0] as { t: string }).t), 0, 'the whole ledger conserves');
    const cache = await seedPool.query(
      `SELECT e.account FROM ledger_entries e
        WHERE e.account_type <> 'system'
        GROUP BY e.account
       HAVING COALESCE((SELECT balance FROM balances b WHERE b.account = e.account), 0) <> SUM(e.delta)`,
    );
    assert.deepEqual(cache.rows, [], 'served balances must equal SUM(delta) after the burst');
  } catch (err) {
    clearInterval(monitor);
    if (violations.length > 0) {
      console.error(`BURST conservation violations: ${JSON.stringify(violations)}`);
    }
    throw err;
  } finally {
    // Always tear down: open listeners/pools keep the test process alive.
    clearInterval(monitor);
    server?.close();
    db?.close();
    await seedPool.end();
    await servedPool.end();
  }
});
