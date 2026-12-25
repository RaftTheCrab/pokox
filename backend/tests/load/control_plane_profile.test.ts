// P6 D2 — the control-plane HTTP profile: the in-process server the contract
// tests boot (e2e_host_client.test.ts pattern) driven by concurrent synthetic
// callers over the real routes — catalog, matchmake, tickets/store+exchange,
// and (when a Postgres URI is provided) the exchange mutations. Reports
// p50/p95/p99 per route and the 429 rate under flood, and asserts the tier
// contract holds under that flood (match 20/min, default 120/min).
//
// Runs hermetic on SQLite; the exchange leg self-skips without POKOX_PG_URI
// (the same posture as od4_exchange_db.test.ts). The per-PR CI job provides
// the service DB, so the profiled routes there include the exchange.
//
// Honest scope note: with no host process registered, matchmake's 200 path
// (slot select + ticket MAC) is not exercised — the measured sample is the
// real route cost up to the honest 503 no_ready_slot, which still includes
// the dead-slot UPDATE and the slot scan (the part plan-19 flags as a hot
// write path). The host-side join path is the bot fleet's job (bot_fleet.cpp).
import assert from 'node:assert/strict';
import { randomBytes } from 'node:crypto';
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { createRequire } from 'node:module';
import test from 'node:test';
import { createControlPlaneServer, signLaunchTicket, type ControlPlaneConfig } from '../../workers/control/src/server.ts';
import { deriveServiceToken } from '../../workers/control/src/auth.ts';
import { pgExchangeSql } from '../../workers/control/src/exchange/exchange-store.ts';
import { makeFirebaseToken, stubGoogleCerts } from '../../workers/control/tests/support/firebase_test_tokens.ts';

const DB_URI = process.env.POKOX_PG_URI ?? '';

type Lat = { samples: number[]; s429: number; s503: number; s200: number; s201: number };

const p = (samples: number[], q: number): number =>
  samples.length === 0 ? -1 : samples.slice().sort((a, b) => a - b)[Math.floor(q * (samples.length - 1))];

const report = (name: string, lat: Lat): void => {
  const n = lat.samples.length;
  console.log(
    `PROFILE ${name} n=${n} p50=${p(lat.samples, 0.5).toFixed(1)}ms p95=${p(lat.samples, 0.95).toFixed(1)}ms` +
      ` p99=${p(lat.samples, 0.99).toFixed(1)}ms 200=${lat.s200} 201=${lat.s201} 503=${lat.s503} 429=${lat.s429}`,
  );
};

async function timed(route: Lat, url: string, init?: RequestInit): Promise<{ status: number; json: Record<string, unknown>; headers: Headers }> {
  const t0 = performance.now();
  const res = await fetch(url, init);
  route.samples.push(performance.now() - t0);
  const status = res.status;
  if (status === 200) route.s200++;
  else if (status === 201) route.s201++;
  else if (status === 429) route.s429++;
  else if (status === 503) route.s503++;
  let json: Record<string, unknown> = {};
  try {
    json = (await res.json()) as Record<string, unknown>;
  } catch {
    // 429s and other empty bodies stay header-only for the assertions below.
  }
  return { status, json, headers: res.headers };
}

test('Control-plane HTTP profile: concurrent callers, latency percentiles, tier behavior under flood', async () => {
  const restoreCerts = stubGoogleCerts();
  // Hoisted so the finally can always tear down: an open listener keeps the
  // event loop (and the test process) alive past a failed assertion.
  let server: ReturnType<typeof createControlPlaneServer>['server'] | undefined;
  let db: ReturnType<typeof createControlPlaneServer>['db'] | undefined;
  let floodServer: ReturnType<typeof createControlPlaneServer>['server'] | undefined;
  let floodDb: ReturnType<typeof createControlPlaneServer>['db'] | undefined;
  let pgPool: { query: (sql: string, values?: unknown[]) => Promise<{ rows: Record<string, unknown>[] }>; end: () => Promise<void> } | undefined;
  try {
    // The exchange legs run only against a real Postgres; without one the
    // profile stays hermetic (the exchange routes would answer 503 fail-closed).
    // pg resolves from the control-plane package's node_modules — this test
    // lives outside it, so plain ESM resolution would not find the package.
    if (DB_URI) {
      const requireFromControlPlane = createRequire(resolve(process.cwd(), 'backend/workers/control/package.json'));
      const pg = requireFromControlPlane('pg') as typeof import('pg');
      pgPool = new pg.Pool({
        connectionString: DB_URI,
        ssl: /localhost|127\.0\.0\.1/.test(DB_URI) ? undefined : { rejectUnauthorized: false },
        max: 5,
      }) as unknown as typeof pgPool;
      // The identity tables the exchange resolves accounts against, applied
      // idempotently (CREATE TABLE IF NOT EXISTS) — the same bookkeeping the
      // od4 contract test does, so this suite is self-sufficient on a fresh DB.
      for (const file of ['0001_accounts.sql', '0002_friends.sql']) {
        await pgPool.query(readFileSync(resolve(process.cwd(), 'server/identity/migrations', file), 'utf8'));
      }
    }

    const runId = randomBytes(4).toString('hex');
    const ticketSecret = `profile_secret_${runId}`;
    const cfg: ControlPlaneConfig = {
      dbPath: ':memory:',
      r2Dir: `/tmp/poko-profile-${runId}/r2`,
      d1SchemaDir: resolve(process.cwd(), 'backend/storage/d1/schema'),
      ticketSecret,
      ...(pgPool ? { exchange: { sql: pgExchangeSql(pgPool as never) } } : {}),
    };
    const booted = createControlPlaneServer(cfg);
    server = booted.server;
    db = booted.db;
    await new Promise<void>((r) => server.listen(0, '127.0.0.1', r));
    const addr = server.address();
    assert(addr && typeof addr !== 'string');
    const base = `http://127.0.0.1:${addr.port}`;
    const serviceHeaders = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken(ticketSecret) };

    // A published game so matchmake resolves a game_id (no slot: the honest
    // 503 no_ready_slot is the measured tail of that route).
    const games = (await (await fetch(`${base}/v1/catalog`)).json()) as { games: Array<{ game_id: string }> };

    // -- Phase 1: concurrent latency profile ----------------------------------
    // Runs BEFORE the single-identity floods: the public/default tier is
    // keyed on the shared anon identity, so the catalog flood below would
    // otherwise starve these samples for a full window.
    //
    // 20 distinct player identities, each playing the client side of the
    // portal flow: catalog read, matchmake, then a handle mint (store with
    // the service token) and its single-use exchange.
    const CALLERS = 20;
    const ROUNDS = 4;
    const catalog: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
    const matchmake: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
    const store: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
    const exchange: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };

    const syntheticTicket = () => {
      const baseTicket = {
        session_id: `sess_${randomBytes(6).toString('hex')}`,
        slot_id: 'slot_profile',
        game_id: games.games[0]?.game_id ?? 'demo-game',
        word_key: 'profile',
        host_addr: '127.0.0.1',
        udp_port: 0,
        ws_port: 17778,
        issued_at: Math.floor(Date.now() / 1000),
        expires_at: Math.floor(Date.now() / 1000) + 30,
      };
      return { ...baseTicket, mac: signLaunchTicket(baseTicket, ticketSecret) };
    };

    const oneCaller = async (who: number): Promise<void> => {
      const headers = {
        'content-type': 'application/json',
        authorization: `Bearer ${makeFirebaseToken({ sub: `fb-profile-${runId}-${who}` })}`,
      };
      for (let round = 0; round < ROUNDS; ++round) {
        const c = await timed(catalog, `${base}/v1/catalog`);
        assert.ok(c.status === 200 || c.status === 429, `catalog 2xx/429, got ${c.status}`);
        if (c.status === 429) continue; // window rolled only if the tier leaked

        const m = await timed(matchmake, `${base}/v1/matchmake`, {
          method: 'POST',
          headers,
          body: JSON.stringify({ game_id: games.games[0]?.game_id ?? 'demo-game', word_key: 'profile' }),
        });
        assert.ok([200, 429, 503].includes(m.status), `matchmake honest status, got ${m.status}`);

        // The store leg rides the shared service identity (30/min economy
        // tier): one round-trip per caller per profile run, so the tier never
        // masks the latency sample.
        if (round === 0 && store.s429 + store.s201 + store.s200 < 30) {
          const handle = randomBytes(32).toString('hex');
          const s = await timed(store, `${base}/v1/tickets/store`, {
            method: 'POST',
            headers: serviceHeaders,
            body: JSON.stringify({
              handle,
              word: 'profile',
              portal_uid: `fb-profile-${runId}-${who}`,
              ticket: syntheticTicket(),
            }),
          });
          assert.equal(s.status, 201, 'handle store succeeds inside the tier');
          const x = await timed(exchange, `${base}/v1/tickets/exchange`, {
            method: 'POST',
            headers,
            body: JSON.stringify({ handle, word: 'profile' }),
          });
          assert.equal(x.status, 200, 'handle exchange returns the stored ticket');
          const replay = await timed(exchange, `${base}/v1/tickets/exchange`, {
            method: 'POST',
            headers,
            body: JSON.stringify({ handle, word: 'profile' }),
          });
          assert.equal(replay.status, 410, 'the handle is single-use');
        }
      }
    };
    await Promise.all(Array.from({ length: CALLERS }, (_, i) => oneCaller(i)));

    report('concurrent:catalog', catalog);
    report('concurrent:matchmake', matchmake);
    report('concurrent:tickets-store', store);
    report('concurrent:tickets-exchange', exchange);
    assert.ok(
      [...catalog.samples, ...matchmake.samples, ...store.samples, ...exchange.samples].every((ms) => Number.isFinite(ms)),
      'every sample is a real duration',
    );

    // -- Phase 2: tier behavior under flood -----------------------------------
    // Runs on its OWN server instance: the rate-limit store is per-server, so
    // the phase-1 callers' consumption of the shared anon identity (public
    // default tier, 120/min) cannot shift the flood's exact tier math.
    const floodBooted = createControlPlaneServer({
      dbPath: ':memory:',
      r2Dir: `/tmp/poko-profile-flood-${runId}/r2`,
      d1SchemaDir: resolve(process.cwd(), 'backend/storage/d1/schema'),
      ticketSecret,
    });
    floodServer = floodBooted.server;
    floodDb = floodBooted.db;
    await new Promise<void>((r) => floodServer.listen(0, '127.0.0.1', r));
    const floodAddr = floodServer.address();
    assert(floodAddr && typeof floodAddr !== 'string');
    const floodBase = `http://127.0.0.1:${floodAddr.port}`;

    // One identity, match tier (20/min): the first 20 requests are admitted
    // (the 503 no_ready_slot IS an admission), the rest must be 429 with a
    // Retry-After — the plan-27 contract the portal rides on.
    const matchFlood: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
    let retryAfter = '';
    for (let i = 0; i < 25; ++i) {
      const r = await timed(matchFlood, `${floodBase}/v1/matchmake`, {
        method: 'POST',
        headers: serviceHeaders,
        body: JSON.stringify({ game_id: games.games[0]?.game_id ?? 'demo-game', word_key: 'any' }),
      });
      if (r.status === 429) retryAfter = r.headers.get('retry-after') ?? '';
    }
    report('flood:matchmake(one-identity)', matchFlood);
    assert.equal(matchFlood.s503, 20, 'exactly the first 20 matchmake calls are admitted per window');
    assert.ok(matchFlood.s429 >= 5, 'the flood must trip the 20/min match tier');
    assert.ok(retryAfter !== '' && Number(retryAfter) >= 1, '429s carry a Retry-After');

    // Public default tier (120/min): 130 catalog reads admit exactly 120.
    const catalogFlood: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
    for (let i = 0; i < 130; ++i) await timed(catalogFlood, `${floodBase}/v1/catalog`);
    report('flood:catalog(public)', catalogFlood);
    assert.equal(catalogFlood.s200, 120, 'exactly 120 catalog reads admitted per window');
    assert.equal(catalogFlood.s429, 10, 'the remainder is refused');

    // -- Phase 3: the exchange under concurrent callers (Postgres only) ------
    if (pgPool) {
      assert.ok(DB_URI.startsWith('postgres'), 'the CI job provides a postgres DSN');
      // Seeded traders trade a small burst here for latency percentiles; the
      // full 100-trader burst with live conservation is exchange_burst.test.ts.
      const list: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
      const fill: Lat = { samples: [], s429: 0, s503: 0, s200: 0, s201: 0 };
      const listingsMade: string[] = [];
      const gameSlug = `profile-${runId}`;
      const owner = await pgPool.query(`INSERT INTO users (handle) VALUES ($1) RETURNING id`, [`owner-${runId}`]);
      await pgPool.query(`INSERT INTO games (slug, owner_id, title) VALUES ($1, $2, 'Profile fixture')`, [gameSlug, Number(owner.rows[0].id)]);
      // The float: every share in circulation is issued here once — the
      // position cap is 5% of issued, so without this the cap would be
      // smaller than a trader's own holding (the od4 seeding pattern).
      await pgPool.query(
        `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
         SELECT $3, g.id, 'float:' || g.slug, $2, 1, $3 FROM games g WHERE g.slug = $1`,
        [gameSlug, 10_000_000, `seed:float:${runId}`],
      );
      // Sellers list, buyers fill — no account both sells and buys. A fill
      // chain where every trader also buys from the next one is exactly the
      // alternating near-equal pattern the wash-trade detector flags (od4),
      // which would freeze accounts mid-profile and 409 the later lists.
      const trader = async (i: number) => {
        const uid = `u-${runId}-t${i}`;
        const account = `player:${uid}`;
        const firebaseUid = `fb-${runId}-t${i}`;
        await pgPool!.query(
          `INSERT INTO pokox_accounts (user_id, firebase_uid, trust_level, device_ids) VALUES ($1, $2, 2, $3)`,
          [uid, firebaseUid, ['dev-fingerprint']],
        );
        const usersRow = await pgPool!.query(`INSERT INTO users (handle) VALUES ($1) RETURNING id`, [uid]);
        await pgPool!.query(
          `INSERT INTO user_legal_state (user_id, age_tier, tos_version, tos_accepted_at, privacy_version, privacy_accepted_at)
           VALUES ($1, 'adult_18_plus', 'v1', now(), 'v1', now())`,
          [Number(usersRow.rows[0].id)],
        );
        const txId = `seed:profile:${uid}`;
        await pgPool!.query(
          `INSERT INTO ledger_entries (tx_id, account, account_type, delta, idem_key, meta)
           VALUES ($1, 'system:mint', 'system', -50000, $2, '{}'), ($1, $3, 'player', 50000, $4, '{}')`,
          [txId, `${txId}:mint`, account, txId],
        );
        await pgPool!.query(
          `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
           SELECT $1, g.id, $2, 100, 1, $3 FROM games g WHERE g.slug = $4`,
          [txId, account, txId, gameSlug],
        );
        const headers = {
          'content-type': 'application/json',
          authorization: `Bearer ${makeFirebaseToken({ sub: firebaseUid })}`,
          'x-pokox-device': 'dev-fingerprint',
        };
        if (i < 6) {
          const listRes = await timed(list, `${base}/v1/exchange/list`, {
            method: 'POST',
            headers,
            body: JSON.stringify({ game: gameSlug, count: 10, price_per_share: 2 }),
          });
          assert.equal(listRes.status, 201, `seller ${i} lists (got ${JSON.stringify(listRes.json)})`);
          listingsMade.push(String(listRes.json.listing_id));
          return;
        }
        // Buyers fill sellers' listings, one each, unique order ids.
        const listingId = listingsMade[i - 6];
        const fillRes = await timed(fill, `${base}/v1/exchange/fill`, {
          method: 'POST',
          headers,
          body: JSON.stringify({ listing_id: listingId, order_id: `o-${runId}-${i}` }),
        });
        assert.equal(fillRes.status, 200, `buyer ${i} fills (got ${JSON.stringify(fillRes.json)})`);
      };
      await Promise.all(Array.from({ length: 6 }, (_, i) => trader(i)));
      await Promise.all(Array.from({ length: 6 }, (_, i) => trader(i + 6)));
      report('exchange:list', list);
      report('exchange:fill', fill);

      // The profile's own conservation check after the small burst; the burst
      // suite asserts it DURING load.
      const bad = await pgPool.query(`SELECT tx_id FROM ledger_entries GROUP BY tx_id HAVING SUM(delta) <> 0`);
      assert.deepEqual(bad.rows, [], 'every tx sums to zero after the profile burst');
    }
  } finally {
    // Always tear down both servers: an open listener keeps the event loop
    // (and the test process) alive long after a failed assertion.
    server?.close();
    floodServer?.close();
    db?.close();
    floodDb?.close();
    await pgPool?.end();
    restoreCerts();
  }
});
