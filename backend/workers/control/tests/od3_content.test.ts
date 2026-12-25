// P4 D1/D2/D3-server — contract tests for the OD-3 PR1 control-plane work:
// display metadata in the registry and catalog, real matchmaker selection
// (referential integrity, live ccu/state, heartbeat expiry), and the
// launch-ticket handle store + exchange.
import assert from 'node:assert/strict';
import { createHash, randomBytes } from 'node:crypto';
import { DatabaseSync } from 'node:sqlite';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer, initDatabase, signLaunchTicket, sweepDeadSlots } from '../src/server.ts';
import { policyFor } from '../src/guard.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { makeFirebaseToken, stubGoogleCerts } from './support/firebase_test_tokens.ts';

const SCHEMA_DIR = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');

function readMigration(name: string): string {
  return readFileSync(join(SCHEMA_DIR, name), 'utf8');
}

/** One booted server on a controllable clock; awaits listen, returns fetch helpers. */
async function boot(opts: { nowMs?: () => number; ticketSecret?: string } = {}) {
  const restoreCerts = stubGoogleCerts();
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-od3-'));
  const ticketSecret = opts.ticketSecret ?? 'od3_test_secret';
  const serviceHeaders = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: SCHEMA_DIR,
    ticketSecret,
    ...(opts.nowMs ? { now: opts.nowMs } : {}),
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
  return { baseUrl, db, serviceHeaders, teardown, ticketSecret };
}

interface CatalogGame {
  game_id: string;
  live_word: string;
  title: string | null;
  description: string | null;
  artwork_cid: string | null;
  category: string | null;
  tags: string[];
  platforms: string[];
}

function makeHandle(): string {
  return randomBytes(32).toString('hex'); // 32 bytes = 64 hex chars
}

/** D3: publish verifies the stored chunk, so tests PUT their bytes first. */
async function putChunk(baseUrl: string, headers: Record<string, string>, bytes: string): Promise<string> {
  const cid = createHash('sha256').update(bytes).digest('hex');
  const put = await fetch(`${baseUrl}/v1/chunks/${cid}`, { method: 'PUT', headers, body: bytes });
  assert.equal(put.status, 201);
  return cid;
}

function ticketFields(overrides: Record<string, unknown> = {}, secret = 'od3_test_secret'): Record<string, unknown> {
  const base = {
    session_id: 'sess_store1',
    slot_id: 'slot_1',
    game_id: 'od3-game',
    word_key: 'aa'.repeat(16),
    host_addr: '127.0.0.1',
    udp_port: 7777,
    ws_port: 7778,
    issued_at: 1000,
    expires_at: 1030,
    ...overrides,
  };
  const mac =
    typeof overrides.mac === 'string'
      ? overrides.mac
      : signLaunchTicket(base as Parameters<typeof signLaunchTicket>[0], secret);
  return { ...base, mac };
}

test('0004 migration adds display metadata columns and existing rows survive', () => {
  const db = new DatabaseSync(':memory:');
  try {
    // Simulate a pre-P4 registry: 0001-0003 applied, one game published.
    db.exec(readMigration('0001_word_reservations.sql'));
    db.exec(readMigration('0002_release_registry.sql'));
    db.exec(readMigration('0003_takedowns.sql'));
    db.prepare(
      `INSERT INTO games (game_id, developer_id, salt, live_word, live_position, live_generation, status, created_at)
       VALUES ('old-game', 'dev_old', x'00', 'oldword', 1, 1, 'active', 123)`,
    ).run();

    initDatabase(db, SCHEMA_DIR);

    const columns = (db.prepare('PRAGMA table_info(games)').all() as Array<{ name: string }>).map((c) => c.name);
    for (const col of ['title', 'description', 'artwork_cid', 'category', 'tags', 'platforms']) {
      assert.ok(columns.includes(col), `games.${col} must exist after 0004`);
    }
    const row = db.prepare('SELECT game_id, live_word, title FROM games WHERE game_id = ?').get('old-game') as {
      game_id: string;
      live_word: string;
      title: string | null;
    };
    assert.equal(row.game_id, 'old-game');
    assert.equal(row.live_word, 'oldword');
    assert.equal(row.title, null);
  } finally {
    db.close();
  }
});

test('publish accepts display metadata and the catalog serves it', async () => {
  const { baseUrl, teardown } = await boot();
  try {
    const cid = await putChunk(baseUrl, { 'x-pokox-service-token': deriveServiceToken('od3_test_secret') }, 'OD3_META');
    const pub = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('od3_test_secret') },
      body: JSON.stringify({
        game_id: 'od3-game',
        developer_id: 'dev_od3',
        word: 'OdThree',
        manifest_cid: cid,
        pkb_hash: 'h1',
        title: 'Poko Odyssey 3',
        description: 'The third odyssey.',
        artwork_cid: cid,
        category: 'adventure',
        tags: ['co-op', 'puzzle'],
        platforms: ['windows', 'android'],
      }),
    });
    assert.equal(pub.status, 201);

    const cat = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(cat.status, 200);
    const { games } = (await cat.json()) as { games: CatalogGame[] };
    assert.equal(games.length, 1);
    const game = games[0];
    assert.equal(game.title, 'Poko Odyssey 3');
    assert.equal(game.description, 'The third odyssey.');
    assert.equal(game.artwork_cid, cid);
    assert.equal(game.category, 'adventure');
    assert.deepEqual(game.tags, ['co-op', 'puzzle']);
    assert.deepEqual(game.platforms, ['windows', 'android']);
    assert.equal(game.live_word, 'OdThree');
  } finally {
    teardown();
  }
});

test('publish rejects an empty title and a malformed artwork CID with 400', async () => {
  const cid = createHash('sha256').update('OD3_BADMETA').digest('hex');
  const headers = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('od3_test_secret') };
  const { baseUrl, teardown } = await boot();
  try {
    for (const [field, value] of [
      ['title', '   '],
      ['title', ''],
      ['artwork_cid', 'not-a-cid'],
      ['artwork_cid', 'ZZ'.repeat(32)],
    ] as const) {
      const res = await fetch(`${baseUrl}/v1/publish`, {
        method: 'POST',
        headers,
        body: JSON.stringify({
          game_id: 'od3-bad',
          developer_id: 'dev_od3',
          word: 'BadMeta',
          manifest_cid: cid,
          pkb_hash: 'h',
          [field]: value,
        }),
      });
      assert.equal(res.status, 400, `${field}=${JSON.stringify(value)} must be rejected`);
      const body = (await res.json()) as { error: string; field: string };
      assert.equal(body.error, 'invalid_publish_metadata');
      assert.equal(body.field, field);
    }
  } finally {
    teardown();
  }
});

test('publish without metadata keeps the catalog honest (nulls and empty arrays)', async () => {
  const { baseUrl, teardown } = await boot();
  try {
    const cid = await putChunk(baseUrl, { 'x-pokox-service-token': deriveServiceToken('od3_test_secret') }, 'OD3_NOMETA');
    const pub = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('od3_test_secret') },
      body: JSON.stringify({ game_id: 'od3-plain', developer_id: 'dev_od3', word: 'PlainWord', manifest_cid: cid, pkb_hash: 'h' }),
    });
    assert.equal(pub.status, 201);
    const { games } = (await (await fetch(`${baseUrl}/v1/catalog`)).json()) as { games: CatalogGame[] };
    assert.equal(games.length, 1);
    assert.equal(games[0].title, null);
    assert.deepEqual(games[0].tags, []);
    assert.deepEqual(games[0].platforms, []);
  } finally {
    teardown();
  }
});

test('slots/register rejects an unknown game_id with 400 and stores ccu/state on known ones', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, db, serviceHeaders, teardown } = await boot({ nowMs: () => now });
  try {
    const cid = await putChunk(baseUrl, serviceHeaders, 'OD3_SLOTS');
    const pub = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ game_id: 'od3-slot-game', developer_id: 'd', word: 'SlotWord', manifest_cid: cid, pkb_hash: 'h' }),
    });
    assert.equal(pub.status, 201);

    const unknown = await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_x', game_id: 'no-such-game' }),
    });
    assert.equal(unknown.status, 400);
    assert.equal(((await unknown.json()) as { error: string }).error, 'unknown_game');

    const reg = await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_1', game_id: 'od3-slot-game', ccu: 7, state: 'ready' }),
    });
    assert.equal(reg.status, 200);
    const row = db.prepare('SELECT ccu, state FROM slot_registry WHERE slot_id = ?').get('slot_1') as {
      ccu: number;
      state: string;
    };
    assert.equal(row.ccu, 7);
    assert.equal(row.state, 'ready');

    // The same registration is a heartbeat: new ccu and state land on the row.
    now += 20_000;
    const beat = await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_1', game_id: 'od3-slot-game', ccu: 12, state: 'draining' }),
    });
    assert.equal(beat.status, 200);
    const updated = db.prepare('SELECT ccu, state FROM slot_registry WHERE slot_id = ?').get('slot_1') as {
      ccu: number;
      state: string;
    };
    assert.equal(updated.ccu, 12);
    assert.equal(updated.state, 'draining');

    // Host-internal states never cross the wire.
    const internalState = await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_1', game_id: 'od3-slot-game', state: 'waking' }),
    });
    assert.equal(internalState.status, 400);
  } finally {
    teardown();
  }
});

test('a heartbeat older than 60s is never selected (503 has no queued key) and the sweep marks it dead', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, db, serviceHeaders, teardown } = await boot({ nowMs: () => now });
  try {
    const cid = await putChunk(baseUrl, serviceHeaders, 'OD3_EXPIRE');
    await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ game_id: 'od3-expire', developer_id: 'd', word: 'ExpireWord', manifest_cid: cid, pkb_hash: 'h' }),
    });
    await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_dead', game_id: 'od3-expire', ccu: 0, state: 'ready' }),
    });

    now += 61_000; // past the 60 s heartbeat window
    const mm = await fetch(`${baseUrl}/v1/matchmake`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-od3-uid' })}` },
      body: JSON.stringify({ game_id: 'od3-expire', word_key: 'aa'.repeat(16) }),
    });
    assert.equal(mm.status, 503);
    const body = (await mm.json()) as Record<string, unknown>;
    assert.deepEqual(body, { error: 'no_ready_slot' }, 'the 503 must carry only the error — no queued placeholder');

    // D1 (OD-5): matchmake no longer writes — the stale row stays 'ready'
    // (but unselectable, per the 503 above) until the periodic sweep runs.
    const row = db.prepare('SELECT state FROM slot_registry WHERE slot_id = ?').get('slot_dead') as { state: string };
    assert.equal(row.state, 'ready', 'matchmake must not write: deferral leaves the stale row ready');
    sweepDeadSlots(db, Math.floor(now / 1000));
    const swept = db.prepare('SELECT state FROM slot_registry WHERE slot_id = ?').get('slot_dead') as { state: string };
    assert.equal(swept.state, 'dead', 'the sweep must mark the expired slot dead, not leave it selectable');
  } finally {
    teardown();
  }
});

test('two ready slots with different CCU select the less-loaded one', async () => {
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    const cid = await putChunk(baseUrl, serviceHeaders, 'OD3_CCUS');
    await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ game_id: 'od3-ccu', developer_id: 'd', word: 'CcuWord', manifest_cid: cid, pkb_hash: 'h' }),
    });
    await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_busy', game_id: 'od3-ccu', ccu: 15, state: 'ready' }),
    });
    await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ slot_id: 'slot_free', game_id: 'od3-ccu', ccu: 3, state: 'ready' }),
    });

    const mm = await fetch(`${baseUrl}/v1/matchmake`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-od3-uid' })}` },
      body: JSON.stringify({ game_id: 'od3-ccu', word_key: 'aa'.repeat(16) }),
    });
    assert.equal(mm.status, 200);
    const body = (await mm.json()) as { slot_id: string };
    assert.equal(body.slot_id, 'slot_free', 'selection must order by the reported ccu, not a dead column');
  } finally {
    teardown();
  }
});

test('guard policy table: tickets/exchange is firebase/match (client/service), tickets/store is service', () => {
  assert.deepEqual(policyFor('POST', '/v1/tickets/exchange'), {
    auth: 'firebase',
    tier: 'match',
    allowedSurfaces: ['client', 'service'],
  });
  assert.deepEqual(policyFor('POST', '/v1/tickets/store'), { auth: 'service', tier: 'economy' });
});

test('ticket store: forged ticket MAC is rejected with 403', async () => {
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    const forged = await fetch(`${baseUrl}/v1/tickets/store`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({
        handle: makeHandle(),
        word: 'ExchangeWord',
        portal_uid: 'fb-forged-uid',
        ticket: ticketFields({ mac: 'ff'.repeat(8) }),
      }),
    });
    assert.equal(forged.status, 403);
    const body = (await forged.json()) as { error: string };
    assert.equal(body.error, 'invalid_ticket_mac');
  } finally {
    teardown();
  }
});

test('ticket exchange: happy path returns the stored ticket fields', async () => {
  const handle = makeHandle();
  const ticket = ticketFields();
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    const store = await fetch(`${baseUrl}/v1/tickets/store`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ handle, word: 'ExchangeWord', portal_uid: 'fb-exchange-uid', ticket }),
    });
    assert.equal(store.status, 201);

    const exchange = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-exchange-uid' })}` },
      body: JSON.stringify({ handle, word: 'ExchangeWord' }),
    });
    assert.equal(exchange.status, 200);
    assert.deepEqual(await exchange.json(), ticket);
  } finally {
    teardown();
  }
});

test('ticket exchange: second use is 410 (single-use)', async () => {
  const handle = makeHandle();
  const { baseUrl, serviceHeaders, teardown } = await boot();
  const firebaseHeaders = {
    'content-type': 'application/json',
    authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-single-use-uid' })}`,
  };
  try {
    await fetch(`${baseUrl}/v1/tickets/store`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ handle, word: 'SingleUseWord', portal_uid: 'fb-single-use-uid', ticket: ticketFields() }),
    });
    const first = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: firebaseHeaders,
      body: JSON.stringify({ handle, word: 'SingleUseWord' }),
    });
    assert.equal(first.status, 200);
    const second = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: firebaseHeaders,
      body: JSON.stringify({ handle, word: 'SingleUseWord' }),
    });
    assert.equal(second.status, 410);
    assert.equal(((await second.json()) as { error: string }).error, 'handle_expired_or_used');
  } finally {
    teardown();
  }
});

test('ticket exchange: past the 60s TTL is 410', async () => {
  let now = 1_000_000_000_000;
  const handle = makeHandle();
  const { baseUrl, serviceHeaders, teardown } = await boot({ nowMs: () => now });
  const firebaseHeaders = {
    'content-type': 'application/json',
    authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-ttl-uid' })}`,
  };
  try {
    await fetch(`${baseUrl}/v1/tickets/store`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ handle, word: 'TtlWord', portal_uid: 'fb-ttl-uid', ticket: ticketFields() }),
    });
    now += 61_000;
    const exchange = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: firebaseHeaders,
      body: JSON.stringify({ handle, word: 'TtlWord' }),
    });
    assert.equal(exchange.status, 410);
  } finally {
    teardown();
  }
});

test('ticket exchange: a different Firebase uid than the minting portal uid is 403', async () => {
  const handle = makeHandle();
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    await fetch(`${baseUrl}/v1/tickets/store`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ handle, word: 'UidWord', portal_uid: 'fb-owner-uid', ticket: ticketFields() }),
    });
    const thief = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-thief-uid' })}`,
      },
      body: JSON.stringify({ handle, word: 'UidWord' }),
    });
    assert.equal(thief.status, 403);
    assert.equal(((await thief.json()) as { error: string }).error, 'uid_mismatch');
  } finally {
    teardown();
  }
});

test('ticket exchange: a word other than the stored one is 403 and malformed requests are 400', async () => {
  const handle = makeHandle();
  const { baseUrl, serviceHeaders, teardown } = await boot();
  const firebaseHeaders = {
    'content-type': 'application/json',
    authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-word-uid' })}`,
  };
  try {
    await fetch(`${baseUrl}/v1/tickets/store`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ handle, word: 'RightWord', portal_uid: 'fb-word-uid', ticket: ticketFields() }),
    });
    const wrongWord = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: firebaseHeaders,
      body: JSON.stringify({ handle, word: 'WrongWord' }),
    });
    assert.equal(wrongWord.status, 403);
    assert.equal(((await wrongWord.json()) as { error: string }).error, 'word_mismatch');

    const malformed = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: firebaseHeaders,
      body: JSON.stringify({ handle: 'not-a-handle', word: 'RightWord' }),
    });
    assert.equal(malformed.status, 400);

    // The wrong-word attempt consumed the single use; the handle is gone.
    const after = await fetch(`${baseUrl}/v1/tickets/exchange`, {
      method: 'POST',
      headers: firebaseHeaders,
      body: JSON.stringify({ handle, word: 'RightWord' }),
    });
    assert.equal(after.status, 410);
  } finally {
    teardown();
  }
});

test('ticket store: malformed handles, words, and tickets are 400', async () => {
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    const cases = [
      { handle: 'short', word: 'OkWord', portal_uid: 'u1', ticket: ticketFields() },
      { handle: makeHandle(), word: 'no', portal_uid: 'u1', ticket: ticketFields() }, // word below 3 chars
      { handle: makeHandle(), word: 'OkWord', portal_uid: '', ticket: ticketFields() },
      { handle: makeHandle(), word: 'OkWord', portal_uid: 'u1', ticket: { ...ticketFields(), mac: undefined } },
      { handle: makeHandle(), word: 'OkWord', portal_uid: 'u1', ticket: 'not-an-object' },
    ];
    for (const body of cases) {
      const res = await fetch(`${baseUrl}/v1/tickets/store`, {
        method: 'POST',
        headers: serviceHeaders,
        body: JSON.stringify(body),
      });
      assert.equal(res.status, 400, `store must reject ${JSON.stringify(body).slice(0, 60)}`);
    }
  } finally {
    teardown();
  }
});
