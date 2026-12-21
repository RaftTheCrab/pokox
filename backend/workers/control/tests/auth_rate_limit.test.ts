// OD-2 D1 — Contract tests for the seam guard: auth (401) and rate-limit
// (429) pins for every route class, deterministic through the injected clock
// (ControlPlaneConfig.now, the PresenceTtlStore pattern).
//
// The store-not-called invariant (PR #28 pattern) is pinned here too: a
// rejected request must cost no route work — a 429'd publish creates no game
// row, a 401'd commit writes no ledger entry.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { RATE_LIMIT_TIERS } from '../src/rate-limit.ts';
import {
  makeFirebaseToken,
  makeForeignSignedToken,
  stubGoogleCerts,
  TEST_PROJECT_ID,
} from './support/firebase_test_tokens.ts';

/** One booted server with a controllable clock; awaits listen and returns fetch helpers. */
async function boot(opts: { nowMs: () => number; ticketSecret?: string }) {
  const restoreCerts = stubGoogleCerts();
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-guard-'));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const ticketSecret = opts.ticketSecret ?? 'guard_test_secret';
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret,
    now: opts.nowMs,
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;
  const serviceHeaders = { 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  const teardown = () => {
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  };
  return { baseUrl, db, serviceHeaders, teardown, ticketSecret };
}

const CID = createHash('sha256').update('GUARD_CHUNK').digest('hex');
const firebaseHeaders = { authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-guard-uid' })}` };

test('every protect-list route answers 401 {error:"unauthorized"} without a credential', async () => {
  const { baseUrl, teardown } = await boot({ nowMs: () => Date.now() });
  try {
    const protectedRequests: Array<Promise<Response>> = [
      // service-protected
      fetch(`${baseUrl}/v1/chunks/${CID}`, { method: 'PUT', body: 'x' }),
      fetch(`${baseUrl}/v1/publish`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/slots/register`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/presence`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/internal/commit`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/tickets/store`, { method: 'POST', body: '{}' }),
      // firebase-protected
      fetch(`${baseUrl}/v1/auth/session`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/presence`),
      fetch(`${baseUrl}/v1/matchmake`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/tickets/exchange`, { method: 'POST', body: '{}' }),
      fetch(`${baseUrl}/v1/wallet/some_user`),
    ];
    for (const res of await Promise.all(protectedRequests)) {
      assert.equal(res.status, 401);
      const body = (await res.json()) as { error: string };
      assert.deepEqual(body, { error: 'unauthorized' });
    }
  } finally {
    teardown();
  }
});

test('firebase-protected routes reject expired, wrong-project, and unsigned tokens with 401', async () => {
  const { baseUrl, teardown } = await boot({ nowMs: () => Date.now() });
  const nowSec = Math.floor(Date.now() / 1000);
  try {
    const cases: Array<[string, Record<string, string>]> = [
      ['expired token', { authorization: `Bearer ${makeFirebaseToken({ sub: 'u1', exp: nowSec - 10 })}` }],
      [
        'wrong-project token',
        { authorization: `Bearer ${makeFirebaseToken({ sub: 'u1', aud: 'other-project' })}` },
      ],
      ['wrong-issuer token', { authorization: `Bearer ${makeFirebaseToken({ sub: 'u1', iss: 'https://evil.example/' + TEST_PROJECT_ID })}` }],
      ['unsigned (foreign-key) token', { authorization: `Bearer ${makeForeignSignedToken({ sub: 'u1' })}` }],
      ['malformed token', { authorization: 'Bearer not-a-jwt' }],
      ['empty bearer', { authorization: 'Bearer ' }],
    ];
    for (const [label, headers] of cases) {
      const res = await fetch(`${baseUrl}/v1/wallet/some_user`, { headers });
      assert.equal(res.status, 401, label);
      assert.deepEqual(await res.json(), { error: 'unauthorized' }, label);
    }
  } finally {
    teardown();
  }
});

test('service-protected routes reject missing and invalid service tokens with 401', async () => {
  const { baseUrl, teardown } = await boot({ nowMs: () => Date.now() });
  try {
    const invalid = await fetch(`${baseUrl}/v1/internal/commit`, {
      method: 'POST',
      headers: { 'x-pokox-service-token': 'wrong-token' },
      body: '{}',
    });
    assert.equal(invalid.status, 401);
    assert.deepEqual(await invalid.json(), { error: 'unauthorized' });

    // A token derived from a DIFFERENT secret is invalid too.
    const otherSecret = await fetch(`${baseUrl}/v1/internal/commit`, {
      method: 'POST',
      headers: { 'x-pokox-service-token': deriveServiceToken('another_secret') },
      body: '{}',
    });
    assert.equal(otherSecret.status, 401);
  } finally {
    teardown();
  }
});

test('/v1/auth/session: 401 without a valid Firebase token, session mapping with one', async () => {
  const { baseUrl, teardown } = await boot({ nowMs: () => Date.now() });
  try {
    const denied = await fetch(`${baseUrl}/v1/auth/session`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ handle: 'Mysti' }),
    });
    assert.equal(denied.status, 401);
    assert.deepEqual(await denied.json(), { error: 'unauthorized' });

    const ok = await fetch(`${baseUrl}/v1/auth/session`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...firebaseHeaders },
      body: JSON.stringify({ handle: 'Mysti' }),
    });
    assert.equal(ok.status, 200);
    const body = (await ok.json()) as { user_id: string; handle: string; trust: string; session_token: string };
    assert.equal(body.handle, 'Mysti');
    assert.ok(body.user_id.startsWith('u_'));
    assert.equal(body.trust, 'Basic');
    assert.ok(body.session_token.length > 10);

    // The same verified identity maps to the same user id (deterministic).
    const again = await fetch(`${baseUrl}/v1/auth/session`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...firebaseHeaders },
      body: JSON.stringify({ handle: 'Mysti' }),
    });
    const againBody = (await again.json()) as { user_id: string };
    assert.equal(againBody.user_id, body.user_id);
  } finally {
    teardown();
  }
});

test('public reads stay open under the default tier; /health is exempt', async () => {
  const { baseUrl, teardown } = await boot({ nowMs: () => Date.now() });
  try {
    const health = await fetch(`${baseUrl}/health`);
    assert.equal(health.status, 200);

    const catalog = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(catalog.status, 200);
    assert.ok((catalog as unknown as { headers: { get(k: string): string | null } }).headers);
    assert.deepEqual(((await catalog.json()) as { games: unknown[] }).games, []);

    const manifest = await fetch(`${baseUrl}/v1/games/no-such-game/manifest`);
    assert.equal(manifest.status, 404); // served (auth passed), game absent

    const chunk = await fetch(`${baseUrl}/v1/chunks/${CID}`);
    assert.equal(chunk.status, 404); // served, chunk absent
  } finally {
    teardown();
  }
});

test('burst over each tier answers 429 with retry-after, deterministically (injected clock)', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, teardown } = await boot({ nowMs: () => now });

  // A service-protected and a firebase-protected route per tier, so both
  // credential paths are pinned against the same tier table.
  const tierCases: Array<{
    tier: keyof typeof RATE_LIMIT_TIERS;
    hit: () => Promise<Response>;
  }> = [
    {
      tier: 'auth', // 10/min — /v1/auth/session
      hit: () =>
        fetch(`${baseUrl}/v1/auth/session`, {
          method: 'POST',
          headers: { 'content-type': 'application/json', ...firebaseHeaders },
          body: JSON.stringify({ handle: 'Mysti' }),
        }),
    },
    {
      tier: 'match', // 20/min — /v1/matchmake
      hit: () =>
        fetch(`${baseUrl}/v1/matchmake`, {
          method: 'POST',
          headers: { 'content-type': 'application/json', ...firebaseHeaders },
          body: JSON.stringify({ game_id: 'g', word_key: 'k' }),
        }),
    },
    {
      tier: 'economy', // 30/min — POST /v1/presence
      hit: () =>
        fetch(`${baseUrl}/v1/presence`, {
          method: 'POST',
          headers: { 'content-type': 'application/json', ...{ 'x-pokox-service-token': deriveServiceToken('guard_test_secret') } },
          body: JSON.stringify({ user_id: 'alice', state: 'online' }),
        }),
    },
    {
      tier: 'publish', // 5/hr — POST /v1/publish
      hit: (() => {
        // Distinct words per admitted publish: re-publishing a reserved word
        // is a 409 route-level conflict, not an admission decision.
        let n = 0;
        return () =>
          fetch(`${baseUrl}/v1/publish`, {
            method: 'POST',
            headers: { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('guard_test_secret') },
            body: JSON.stringify({ game_id: 'g', developer_id: 'd', word: `burst${n}`, manifest_cid: CID, pkb_hash: 'h' }),
          }).then((res) => {
            n += 1;
            return res;
          });
      })(),
    },
  ];

  try {
    // D3: publish verifies the stored chunk, so the GUARD_CHUNK bytes must
    // be in the store before any publish is admitted in this window.
    await fetch(`${baseUrl}/v1/chunks/${CID}`, {
      method: 'PUT',
      headers: { 'x-pokox-service-token': deriveServiceToken('guard_test_secret') },
      body: 'GUARD_CHUNK',
    });

    // Matchmake needs a Ready slot to return 200; register one first. The
    // slot must reference a registered game (P4 D2 referential integrity),
    // so publish the game too — that consumes one publish-tier hit.
    const publishSetup = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('guard_test_secret') },
      body: JSON.stringify({ game_id: 'g', developer_id: 'd', word: 'burstgame', manifest_cid: CID, pkb_hash: 'h' }),
    });
    assert.ok([200, 201].includes(publishSetup.status));
    const slotReg = await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('guard_test_secret') },
      body: JSON.stringify({ slot_id: 'slot_burst', game_id: 'g', udp_port: 7777, ws_port: 7778 }),
    });
    assert.ok([200, 201].includes(slotReg.status));

    for (const { tier } of tierCases) {
      const policy = RATE_LIMIT_TIERS[tier];
      const { hit } = tierCases.find((c) => c.tier === tier)!;
      // The slot registration above consumed one economy-tier hit; the
      // game publish and the D3 chunk PUT (both publish tier, same
      // tier:service identity) consumed two publish-tier hits.
      const priorConsumed = tier === 'economy' ? 1 : tier === 'publish' ? 2 : 0;
      for (let i = 0; i < policy.limit - priorConsumed; i += 1) {
        const res = await hit();
        assert.ok(res.status >= 200 && res.status < 300, `${tier} hit ${i + 1} should be admitted, got ${res.status}`);
        res.body?.cancel();
      }
      const blocked = await hit();
      assert.equal(blocked.status, 429, `${tier} over-limit must be 429`);
      const retryAfter = blocked.headers.get('retry-after');
      assert.ok(retryAfter && Number(retryAfter) >= 1, `${tier} must carry retry-after`);
      const body = (await blocked.json()) as { error: string; tier: string };
      assert.equal(body.error, 'rate_limited');
      assert.equal(body.tier, tier);
    }

    // Determinism: advancing the clock past the auth window admits again.
    now += RATE_LIMIT_TIERS.auth.windowSec * 1000 + 1;
    const recovered = await fetch(`${baseUrl}/v1/auth/session`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...firebaseHeaders },
      body: JSON.stringify({ handle: 'Mysti' }),
    });
    assert.equal(recovered.status, 200, 'window expiry admits again');
  } finally {
    teardown();
  }
});

test('default tier throttles public reads (120/min) deterministically', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, teardown } = await boot({ nowMs: () => now });
  try {
    const policy = RATE_LIMIT_TIERS.default;
    for (let i = 0; i < policy.limit; i += 1) {
      const res = await fetch(`${baseUrl}/v1/catalog`);
      assert.equal(res.status, 200, `default hit ${i + 1}`);
      res.body?.cancel();
    }
    const blocked = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(blocked.status, 429);
    assert.ok(blocked.headers.get('retry-after'));
    now += policy.windowSec * 1000 + 1;
    const recovered = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(recovered.status, 200);
  } finally {
    teardown();
  }
});

test('store-not-called: rejected requests cost no route work', async () => {
  let now = 1_000_000_000_000;
  const { baseUrl, db, serviceHeaders, teardown } = await boot({ nowMs: () => now });
  try {
    // D3: admitted publishes verify the stored chunk first.
    await fetch(`${baseUrl}/v1/chunks/${CID}`, { method: 'PUT', headers: serviceHeaders, body: 'GUARD_CHUNK' });

    // A 401'd commit writes no ledger row.
    const denied = await fetch(`${baseUrl}/v1/internal/commit`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ from_account: 'a', to_account: 'b', amount: 5, idem_key: 'k1' }),
    });
    assert.equal(denied.status, 401);
    const ledgerAfter401 = db.prepare('SELECT COUNT(*) AS n FROM local_ledger').get() as { n: number };
    assert.equal(ledgerAfter401.n, 0);

    // A 429'd publish creates no game row (the route handler never ran).
    // Distinct words: re-publishing a reserved word is a route-level 409.
    // The chunk PUT above consumed one publish-tier slot, so one fewer
    // publish is admitted in this window.
    for (let i = 0; i < RATE_LIMIT_TIERS.publish.limit - 1; i += 1) {
      const res = await fetch(`${baseUrl}/v1/publish`, {
        method: 'POST',
        headers: { 'content-type': 'application/json', ...serviceHeaders },
        body: JSON.stringify({ game_id: 'g1', developer_id: 'd1', word: `word${i}`, manifest_cid: CID, pkb_hash: 'h' }),
      });
      assert.ok(res.status >= 200 && res.status < 300, `admitted publish ${i} got ${res.status}`);
      res.body?.cancel();
    }
    // The admitted publishes created exactly one game (first creates, the
    // rest update the same row).
    const gamesAfterAdmitted = db.prepare('SELECT COUNT(*) AS n FROM games').get() as { n: number };
    assert.equal(gamesAfterAdmitted.n, 1);

    const blockedPub = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({ game_id: 'g1', developer_id: 'd1', word: 'word_late', manifest_cid: CID, pkb_hash: 'h' }),
    });
    assert.equal(blockedPub.status, 429);
    const games = db.prepare('SELECT COUNT(*) AS n FROM games').get() as { n: number };
    assert.equal(games.n, 1, 'a 429d publish must not touch the games table');

    // Blocked attempts do not extend the window: the next admitted hit is
    // exactly one slot later, not pushed out by the flood.
    now += 1000;
    const admitted = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({ game_id: 'g1', developer_id: 'd1', word: 'word_late', manifest_cid: CID, pkb_hash: 'h' }),
    });
    assert.equal(admitted.status, 429, 'window has not expired yet');
  } finally {
    teardown();
  }
});

test('oversized body is 413 and redacted (no detail leak)', async () => {
  const { baseUrl, teardown } = await boot({ nowMs: () => Date.now() });
  try {
    // An oversized body (over the 1 MiB readJson cap) throws inside the
    // route chain; P6 D5 (P2-2) maps it to 413 — a too-big body is the
    // client's doing, not an internal error — and the response must not
    // echo the error text.
    const big = 'x'.repeat(1024 * 1024 + 16);
    const res = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken('guard_test_secret') },
      body: JSON.stringify({ pad: big }),
    });
    assert.equal(res.status, 413);
    const body = (await res.json()) as { error: string; detail?: unknown };
    assert.equal(body.error, 'payload_too_large');
    assert.equal(body.detail, undefined, 'no detail field may leak');
  } finally {
    teardown();
  }
});
