// OD-4 P5 D2 — the Exchange contract: every acceptance criterion trades
// through the real HTTP routes against a seeded Postgres (plan-21 discipline),
// reconciling ledger_entries after each operation:
//   - list/fill/cancel leave SUM(delta) == 0 per tx_id (primary and secondary)
//   - a retried order id posts once and returns the original outcome
//   - sub-18 / non-step-up callers get 403 with zero writes (store-not-called)
//   - breaker and position-cap rejections with mapped errors, zero writes
//   - the wash window: 4 alternating near-equal trades flag exactly one case,
//     freeze the pair's open listings (escrow resolved back), and the overturn
//     restores pre-trade balances
//   - velocity: the 1,001st transaction is refused with the machine reason
//
// Self-skips without POKOX_PG_URI, so a bare `node --test` stays hermetic; the
// CI node-portal job provides the service DB and applies the backend
// migrations before this suite runs.
import assert from 'node:assert/strict';
import { readFileSync, readdirSync } from 'node:fs';
import { resolve } from 'node:path';
import { randomUUID } from 'node:crypto';
import test from 'node:test';
import { createControlPlaneServer, type ControlPlaneConfig } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { pgExchangeSql } from '../src/exchange/exchange-store.ts';
import { makeFirebaseToken, stubGoogleCerts } from './support/firebase_test_tokens.ts';

const DB_URI =
  process.env.POKOX_PG_URI ||
  process.env.AIVEN_1_PG_URI ||
  process.env.AIVEN_2_PG_URI ||
  process.env.AIVEN_3_PG_URI ||
  '';

test('Exchange contract: trades through the real routes on a seeded DB', { skip: !DB_URI && 'POKOX_PG_URI is not set' }, async () => {
  const restoreCerts = stubGoogleCerts();
  // pg is imported lazily: the hermetic run above never needs it.
  const { default: pg } = await import('pg');
  const pool = new pg.Pool({
    connectionString: DB_URI,
    ssl: /localhost|127\.0\.0\.1/.test(DB_URI) ? undefined : { rejectUnauthorized: false },
    max: 2,
  });

  // Backend migrations (BAK-01) + the host identity tables the ledger adapter
  // and the exchange resolve accounts against (pokox_accounts), mirroring
  // migrate.sh / D1's seeded-DB bookkeeping exactly.
  await pool.query(
    `CREATE TABLE IF NOT EXISTS schema_migrations (
       name TEXT PRIMARY KEY, applied_at TIMESTAMPTZ NOT NULL DEFAULT now())`,
  );
  const migrationsDir = resolve(process.cwd(), 'backend/storage/postgres/migrations');
  for (const file of readdirSync(migrationsDir).filter((f) => f.endsWith('.sql')).sort()) {
    const applied = await pool.query('SELECT 1 FROM schema_migrations WHERE name = $1', [file]);
    if (applied.rows.length > 0) continue;
    await pool.query(readFileSync(resolve(migrationsDir, file), 'utf8'));
    await pool.query('INSERT INTO schema_migrations (name) VALUES ($1)', [file]);
  }
  await pool.query(
    `CREATE TABLE IF NOT EXISTS pokox_schema_migrations (
       version int PRIMARY KEY, name text NOT NULL,
       applied_at timestamptz NOT NULL DEFAULT now())`,
  );
  const identityDir = resolve(process.cwd(), 'server/identity/migrations');
  for (const file of ['0001_accounts.sql', '0002_friends.sql']) {
    await pool.query(readFileSync(resolve(identityDir, file), 'utf8'));
  }

  // -- Seeding ----------------------------------------------------------------

  const runId = randomUUID().slice(0, 8);
  const gameSlug = `bakery-${runId}`;
  const ISSUED = 10_000_000; // position cap: 500,000 shares

  /** A trusted adult with device step-up completed and a funded ledger wallet. */
  async function seedPlayer(name: string, opts: { ageTier?: string; devices?: string[]; trust?: number; pokoins?: number; shares?: number } = {}): Promise<{
    uid: string;
    account: string;
    headers: Record<string, string>;
  }> {
    const uid = `u-${runId}-${name}`;
    const firebaseUid = `fb-${runId}-${name}`;
    const account = `player:${uid}`;
    await pool.query(
      `INSERT INTO pokox_accounts (user_id, firebase_uid, trust_level, device_ids)
       VALUES ($1, $2, $3, $4)`,
      [uid, firebaseUid, opts.trust ?? 2, opts.devices ?? ['dev-fingerprint']],
    );
    // The backend-tree user row carries the opaque account id in `handle` —
    // the documented bridge to user_legal_state until identity unification.
    const usersRow = await pool.query<{ id: string }>(
      `INSERT INTO users (handle) VALUES ($1) RETURNING id`,
      [uid],
    );
    await pool.query(
      `INSERT INTO user_legal_state (user_id, age_tier, tos_version, tos_accepted_at, privacy_version, privacy_accepted_at)
       VALUES ($1, $2, 'v1', now(), 'v1', now())`,
      [Number(usersRow.rows[0].id), opts.ageTier ?? 'adult_18_plus'],
    );
    if ((opts.pokoins ?? 0) > 0) {
      const txId = `seed:pokoins:${uid}`;
      await pool.query(
        `INSERT INTO ledger_entries (tx_id, account, account_type, delta, idem_key, meta)
         VALUES ($1, 'system:mint', 'system', $2, $3, '{}'),
                ($1, $4, 'player', $5, $6, '{}')`,
        [txId, -opts.pokoins, `${txId}:mint`, account, opts.pokoins, txId],
      );
    }
    if ((opts.shares ?? 0) > 0) {
      const txId = `seed:shares:${uid}`;
      await pool.query(
        `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
         SELECT $1, g.id, $2, $3, 1, $4 FROM games g WHERE g.slug = $5`,
        [txId, account, opts.shares, txId, gameSlug],
      );
    }
    // Raw seed rows bypass the adapter, so refresh the balances cache here —
    // reconciliation then checks the routes' own refreshes against an honest
    // baseline.
    await refreshCache();
    return {
      uid,
      account,
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${makeFirebaseToken({ sub: firebaseUid })}`,
        'x-pokox-device': 'dev-fingerprint',
      },
    };
  }

  // The game's owner row: games.owner_id references users(id).
  const owner = await pool.query<{ id: string }>(
    `INSERT INTO users (handle) VALUES ($1) RETURNING id`,
    [`owner-${runId}`],
  );
  /** The raw seeds never pass through the adapter, so refresh the balances
   * cache the same way the adapter's refreshBalances would (derived from
   * ledger_entries, non-negative accounts only) — reconciliation then checks
   * the routes' own refreshes against an honest baseline. */
  async function refreshCache(): Promise<void> {
    await pool.query(
      `INSERT INTO balances (account, balance, updated_at)
       SELECT account, total, now()
         FROM (SELECT account, SUM(delta) AS total
                 FROM ledger_entries
                WHERE account_type <> 'system'
                GROUP BY account) s
        WHERE s.total >= 0
       ON CONFLICT (account) DO UPDATE SET balance = EXCLUDED.balance, updated_at = now()`,
    );
  }

  await pool.query(
    `INSERT INTO games (slug, owner_id, title) VALUES ($1, $2, 'Exchange fixture')`,
    [gameSlug, Number(owner.rows[0].id)],
  );
  // The float: every share in circulation is issued here once.
  await pool.query(
    `INSERT INTO share_entries (tx_id, game_id, account, delta, price, idem_key)
     SELECT $3, g.id, 'float:' || g.slug, $2, 1, $3
       FROM games g WHERE g.slug = $1`,
    [gameSlug, ISSUED, `seed:float:${runId}`],
  );
  await refreshCache();

  // -- Boot the real control plane with the exchange wired --------------------

  const ticketSecret = 'exchange_contract_secret';
  const serviceHeaders = {
    'content-type': 'application/json',
    'x-pokox-service-token': deriveServiceToken(ticketSecret),
  };
  const cfg: ControlPlaneConfig = {
    dbPath: ':memory:',
    r2Dir: `/tmp/poko-exchange-${runId}/r2`,
    d1SchemaDir: resolve(process.cwd(), 'backend/storage/d1/schema'),
    ticketSecret,
    exchange: { sql: pgExchangeSql(pool) },
  };
  const { server } = createControlPlaneServer(cfg);
  await new Promise<void>((r) => server.listen(0, '127.0.0.1', r));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const base = `http://127.0.0.1:${addr.port}`;

  const post = async (path: string, headers: Record<string, string>, body: unknown) => {
    const res = await fetch(`${base}${path}`, { method: 'POST', headers, body: JSON.stringify(body) });
    return { status: res.status, json: (await res.json()) as Record<string, unknown> };
  };
  const get = async (path: string) => {
    const res = await fetch(`${base}${path}`);
    return { status: res.status, json: (await res.json()) as Record<string, unknown> };
  };

  // Reconciliation: every tx sums to zero, the whole ledger conserves, and the
  // balances cache agrees with the derived sums (plan-21).
  async function reconcile(): Promise<void> {
    const bad = await pool.query(
      `SELECT tx_id FROM ledger_entries GROUP BY tx_id HAVING SUM(delta) <> 0`,
    );
    assert.deepEqual(bad.rows, [], 'every tx_id must sum to zero');
    const total = await pool.query<{ t: string }>(
      `SELECT COALESCE(SUM(delta), 0)::text AS t FROM ledger_entries`,
    );
    assert.equal(Number(total.rows[0].t), 0, 'the whole ledger must conserve');
    const cache = await pool.query(
      `SELECT e.account FROM ledger_entries e
        WHERE e.account_type <> 'system'
        GROUP BY e.account
       HAVING COALESCE((SELECT balance FROM balances b WHERE b.account = e.account), 0) <> SUM(e.delta)`,
    );
    assert.deepEqual(cache.rows, [], 'served balances must equal SUM(delta)');
  }

  /** Row counts across every write surface — a refusal must change none. */
  async function counts(): Promise<Record<string, string>> {
    const res = await pool.query(`
      SELECT (SELECT COUNT(*) FROM ledger_entries)::text AS ledger,
             (SELECT COUNT(*) FROM share_entries)::text AS shares,
             (SELECT COUNT(*) FROM share_listings)::text AS listings,
             (SELECT COUNT(*) FROM cases)::text AS cases,
             (SELECT COUNT(*) FROM audit_log)::text AS audit`);
    return res.rows[0] as Record<string, string>;
  }

  async function pokoinBalance(account: string): Promise<number> {
    const res = await pool.query<{ s: string }>(
      `SELECT COALESCE(SUM(delta), 0)::text AS s FROM ledger_entries WHERE account = $1`,
      [account],
    );
    return Number(res.rows[0].s);
  }

  try {
    const p1 = await seedPlayer('p1', { pokoins: 10_000_000, shares: 100_000 });
    const p2 = await seedPlayer('p2', { pokoins: 10_000_000, shares: 60_000 });
    const p3 = await seedPlayer('p3', { pokoins: 10_000_000, shares: 600_000 });
    await seedPlayer('teen', { ageTier: 'teen_13_17', pokoins: 1_000, shares: 10 });
    await seedPlayer('nodevice', { devices: [] });
    const p4 = await seedPlayer('p4', { pokoins: 1_000_000, shares: 1_000 });
    const p5 = await seedPlayer('p5', { pokoins: 1_000_000, shares: 1_000 });

    // 1. list (secondary): escrow holds the shares; the ledger still conserves.
    const list1 = await post('/v1/exchange/list', p1.headers, { game: gameSlug, count: 40_000, price_per_share: 2 });
    assert.equal(list1.status, 201, JSON.stringify(list1.json));
    const listing1 = list1.json.listing_id as number;
    const escrowRows = await pool.query(
      `SELECT account, delta FROM share_entries WHERE tx_id = $1 ORDER BY delta`,
      [`share_escrow:${listing1}`],
    );
    assert.deepEqual(
      escrowRows.rows.map((r) => [r.account, Number(r.delta)]),
      [[`player:${p1.uid}`, -40_000], [`escrow:${listing1}`, 40_000]],
    );
    await reconcile();

    // 2. fill (secondary): the atomic dual-ledger order — 85/15 split, escrow
    // delivers, every tx conserves, served balances match derived sums.
    const before1 = await pokoinBalance(`player:${p1.uid}`);
    const before2 = await pokoinBalance(`player:${p2.uid}`);
    const voidBefore = await pokoinBalance('void');
    const fill1 = await post('/v1/exchange/fill', p2.headers, { listing_id: listing1, order_id: `o1-${runId}` });
    assert.equal(fill1.status, 200, JSON.stringify(fill1.json));
    assert.equal(fill1.json.gross, 80_000);
    assert.equal(fill1.json.net, 68_000);
    assert.equal(fill1.json.tax, 12_000);
    assert.equal((await pokoinBalance(`player:${p1.uid}`)) - before1, 68_000);
    assert.equal((await pokoinBalance(`player:${p2.uid}`)) - before2, -80_000);
    // void is shared across runs on the seeded DB — assert the fill's own 15%.
    assert.equal((await pokoinBalance('void')) - voidBefore, 12_000);
    await reconcile();

    // 2b. retried order id: posts once, returns the original outcome (ECO-02).
    const ledgerBefore = (await counts()).ledger;
    const replay = await post('/v1/exchange/fill', p2.headers, { listing_id: listing1, order_id: `o1-${runId}` });
    assert.equal(replay.status, 200);
    assert.equal(replay.json.idempotent_replay, true);
    assert.equal((await counts()).ledger, ledgerBefore, 'a replay posts zero rows');
    await reconcile();

    // 3. cancel: escrow resolves back, the listing closes.
    const listC = await post('/v1/exchange/list', p1.headers, { game: gameSlug, count: 5_000, price_per_share: 2 });
    assert.equal(listC.status, 201);
    const cancel = await post('/v1/exchange/cancel', p1.headers, { listing_id: listC.json.listing_id });
    assert.equal(cancel.status, 200, JSON.stringify(cancel.json));
    assert.equal(cancel.json.status, 'cancelled');
    const p1Shares = await pool.query<{ s: string }>(
      `SELECT COALESCE(SUM(delta), 0)::text AS s FROM share_entries WHERE account = $1`,
      [`player:${p1.uid}`],
    );
    assert.equal(Number(p1Shares.rows[0].s), 60_000, '100,000 seeded − 40,000 sold − 5,000 escrowed + 5,000 cancelled back');
    await reconcile();

    // 3b. cancel by anyone but the seller is a 403 with zero writes.
    const before = await counts();
    const cancelOther = await post('/v1/exchange/cancel', p2.headers, { listing_id: listC.json.listing_id });
    assert.equal(cancelOther.status, 403);
    assert.equal(cancelOther.json.error, 'not_listing_seller');
    assert.deepEqual(await counts(), before);

    // 4. the book is a public read of open listings.
    const book = await get(`/v1/exchange/book/${gameSlug}`);
    assert.equal(book.status, 200);
    const bookListings = book.json.listings as Array<Record<string, unknown>>;
    assert.ok(!bookListings.some((l) => l.listing_id === listC.json.listing_id), 'cancelled listings stay off the book');
    assert.ok(bookListings.every((l) => l.status === 'open'), 'the book carries open listings only');

    // 5. sub-18: 403 age_restricted, zero writes anywhere.
    const teen = await seedPlayer('teen2', { ageTier: 'teen_13_17', pokoins: 1_000, shares: 10 });
    const before5 = await counts();
    const teenList = await post('/v1/exchange/list', teen.headers, { game: gameSlug, count: 1, price_per_share: 1 });
    assert.equal(teenList.status, 403);
    assert.equal(teenList.json.error, 'age_restricted');
    assert.deepEqual(await counts(), before5);

    // 5b. G5 step-up: no bound device fingerprint, 403, zero writes.
    const noDev = await seedPlayer('nodevice2', { devices: [] });
    const before5b = await counts();
    const noDevList = await post('/v1/exchange/list', noDev.headers, { game: gameSlug, count: 1, price_per_share: 1 });
    assert.equal(noDevList.status, 403);
    assert.equal(noDevList.json.error, 'device_trust_required');
    const wrongDevHeaders = { ...noDev.headers, 'x-pokox-device': 'unbound-device' };
    const wrongDev = await post('/v1/exchange/list', wrongDevHeaders, { game: gameSlug, count: 1, price_per_share: 1 });
    assert.equal(wrongDev.status, 403);
    assert.deepEqual(await counts(), before5b);

    // 5c. an unauthenticated caller never reaches the gate at all.
    const anon = await post('/v1/exchange/list', { 'content-type': 'application/json' }, { game: gameSlug, count: 1, price_per_share: 1 });
    assert.equal(anon.status, 401);
    assert.deepEqual(await counts(), before5b);

    // 6. circuit breaker: a price beyond ±10% of the 24h reference is refused
    // with the mapped error and zero writes (the reference is fill 1's price 2).
    const listB = await post('/v1/exchange/list', p2.headers, { game: gameSlug, count: 1_000, price_per_share: 3 });
    assert.equal(listB.status, 201);
    const before6 = await counts();
    const breakerFill = await post('/v1/exchange/fill', p1.headers, { listing_id: listB.json.listing_id, order_id: `breaker-${runId}` });
    assert.equal(breakerFill.status, 409, JSON.stringify(breakerFill.json));
    assert.equal(breakerFill.json.error, 'breaker_tripped');
    assert.deepEqual(await counts(), before6);

    // 7. position cap: a fill that would take the buyer past 5% of issued is
    // refused (priced inside the breaker band so the cap is what trips).
    const listCap = await post('/v1/exchange/list', p3.headers, { game: gameSlug, count: 470_000, price_per_share: 2 });
    assert.equal(listCap.status, 201);
    const before7 = await counts();
    const capFill = await post('/v1/exchange/fill', p2.headers, { listing_id: listCap.json.listing_id, order_id: `cap-${runId}` });
    assert.equal(capFill.status, 409, JSON.stringify(capFill.json));
    assert.equal(capFill.json.error, 'position_cap');
    assert.deepEqual(await counts(), before7);

    // 8. wash trades on the live path: 4 alternating near-equal fills flag
    // exactly one case, freeze the pair's open listings (escrow resolved back
    // via the balanced path), and the overturn restores pre-trade balances.
    const washBefore = {
      p4: await pokoinBalance(`player:${p4.uid}`),
      p5: await pokoinBalance(`player:${p5.uid}`),
      counts: await counts(),
    };
    const washListing = async (seller: typeof p4, count: number) => {
      const res = await post('/v1/exchange/list', seller.headers, { game: gameSlug, count, price_per_share: 2 });
      assert.equal(res.status, 201, JSON.stringify(res.json));
      return res.json.listing_id as number;
    };
    const washFill = async (buyer: typeof p4, listingId: number, order: string) => {
      const res = await post('/v1/exchange/fill', buyer.headers, { listing_id: listingId, order_id: `${order}-${runId}` });
      assert.equal(res.status, 200, JSON.stringify(res.json));
      return res.json;
    };
    // p4 lists, p5 buys; p5 lists, p4 buys; … buyers alternate.
    await washFill(p5, await washListing(p4, 100), 'w1');
    await washFill(p4, await washListing(p5, 100), 'w2');
    await washFill(p5, await washListing(p4, 100), 'w3');
    // An extra OPEN listing for the freeze to suspend.
    const openListing = await washListing(p5, 50);
    const fourth = await washFill(p4, await washListing(p5, 100), 'w4');
    assert.ok(fourth.fraud_case_id, 'the fourth alternating trade flags the pair');

    // Exactly one case, ordered into review with the wash ceiling.
    const caseRows = await pool.query(
      `SELECT id, subject, state, detail FROM cases WHERE signal = 'wash_trade' AND detail->>'game' = $1`,
      [gameSlug],
    );
    assert.equal(caseRows.rows.length, 1, 'exactly one case for the pair');
    const fraudCase = caseRows.rows[0];
    assert.equal(fraudCase.state, 'open');
    assert.ok(Number(fraudCase.detail.review_priority) > 50, 'the wash finding orders the review queue');
    assert.equal(fraudCase.detail.trust_band, 'watch');
    // The pair's open listing froze; escrow resolved back to the seller.
    const frozenListing = await pool.query<{ status: string }>(
      `SELECT status FROM share_listings WHERE id = $1`,
      [openListing],
    );
    assert.equal(frozenListing.rows[0].status, 'frozen');
    assert.deepEqual(fraudCase.detail.listing_ids, [openListing]);
    const escrowAfterFreeze = await pool.query(
      `SELECT COALESCE(SUM(delta), 0)::text AS s FROM share_entries WHERE account = $1`,
      [`escrow:${openListing}`],
    );
    assert.equal(Number(escrowAfterFreeze.rows[0].s), 0, 'freeze resolves escrow back to the seller');
    const auditRows = await pool.query(
      `SELECT action FROM audit_log WHERE subject = $1 OR subject = $2`,
      [`case:${fraudCase.id}`, `listing:${openListing}`],
    );
    assert.ok(auditRows.rows.length >= 2, 'freeze transitions land in audit_log');
    assert.deepEqual(
      auditRows.rows.map((r) => r.action).sort(),
      ['fraud_case_opened', 'listing_frozen'],
    );

    // Overturn: the reversal restores pre-trade balances; the frozen listing
    // re-opens with escrow re-held; the case closes; audit rows land.
    const unfreeze = await post('/v1/exchange/unfreeze', serviceHeaders, { case_id: fraudCase.id });
    assert.equal(unfreeze.status, 200, JSON.stringify(unfreeze.json));
    assert.equal(unfreeze.json.reversed_tx_ids.length, 4, 'all four flagged trades reverse');
    assert.equal(await pokoinBalance(`player:${p4.uid}`), washBefore.p4, 'pre-trade balances restored');
    assert.equal(await pokoinBalance(`player:${p5.uid}`), washBefore.p5);
    const caseAfter = await pool.query<{ state: string }>(`SELECT state FROM cases WHERE id = $1`, [fraudCase.id]);
    assert.equal(caseAfter.rows[0].state, 'closed');
    const reopened = await pool.query<{ status: string }>(`SELECT status FROM share_listings WHERE id = $1`, [openListing]);
    assert.equal(reopened.rows[0].status, 'open');
    await reconcile();

    // 9. velocity: the 1,001st transaction of the day is refused with the
    // machine reason and zero writes (the gate counts distinct ledger txs).
    const p6 = await seedPlayer('p6', { pokoins: 1_000, shares: 100 });
    // 999 velocity transactions today (+ the seed tx = 1,000 counted): the next
    // order is the 1,001st transaction of the day and must be refused.
    const velocityRows: string[] = [];
    for (let i = 0; i < 999; i++) velocityRows.push(`('velocity:${p6.uid}:${i}', 'system:mint', 'system', -1, 'velocity:${p6.uid}:${i}:mint', '{}'), ('velocity:${p6.uid}:${i}', 'player:${p6.uid}', 'player', 1, 'velocity:${p6.uid}:${i}', '{}')`);
    await pool.query(
      `INSERT INTO ledger_entries (tx_id, account, account_type, delta, idem_key, meta) VALUES ${velocityRows.join(',')}`,
    );
    await refreshCache();
    const velocityListing = await post('/v1/exchange/list', p6.headers, { game: gameSlug, count: 1, price_per_share: 1 });
    assert.equal(velocityListing.status, 403, JSON.stringify(velocityListing.json));
    assert.equal(velocityListing.json.error, 'daily_tx_limit');
    const velocityFill = await post('/v1/exchange/fill', p6.headers, { listing_id: listing1, order_id: `v-${runId}` });
    assert.equal(velocityFill.status, 403);
    assert.equal(velocityFill.json.error, 'daily_tx_limit');
    await reconcile();
  } finally {
    server.close();
    await pool.end();
    restoreCerts();
  }
});
