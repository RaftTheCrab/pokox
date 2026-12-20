// OD-4 P5 D4 — contract tests for the moderation loop's control-plane legs:
// the ops read path (service-tier GET /v1/moderation/events|cases,
// newest-first, 503 fail-closed without a configured source), the takedown
// route (machine reason codes, 200 → catalog + manifest exclusion, the
// takedowns row and its release_audit append in one transaction), and the
// publish route's quarantine state (tier 0 auto-publishes; every tiered
// submission lands 'quarantined' and is excluded from the catalog).
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { policyFor } from '../src/guard.ts';
import { routeSubmission } from '../src/review-routing.ts';
import type { ModerationCaseRow, ModerationEventRow, ModerationSource } from '../src/moderation-source.ts';

const SCHEMA_DIR = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');

interface BootOptions {
  moderationSource?: ModerationSource;
}

async function boot(opts: BootOptions = {}) {
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-od4-d4-'));
  const ticketSecret = 'od4_d4_test_secret';
  const serviceHeaders = { 'content-type': 'application/json', 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  // Injectable clock: the publish tier is 5/hour, so tests that publish
  // several times advance the clock a window at a time instead of fighting
  // the limiter the contract depends on.
  let clockMs = 1_766_000_000_000;
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: SCHEMA_DIR,
    ticketSecret,
    moderationSource: opts.moderationSource,
    now: () => clockMs,
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;
  const teardown = () => {
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
  };
  return { baseUrl, db, serviceHeaders, teardown, advanceAnHour: () => { clockMs += 3_600_000; } };
}

async function publishGame(
  baseUrl: string,
  serviceHeaders: Record<string, string>,
  gameId: string,
  word: string,
  extraBody: Record<string, unknown> = {},
): Promise<{ status: number; body: Record<string, unknown> }> {
  const bytes = Buffer.from(`D4_BUNDLE_${gameId}_${word}`);
  const cid = createHash('sha256').update(bytes).digest('hex');
  const put = await fetch(`${baseUrl}/v1/chunks/${cid}`, { method: 'PUT', headers: serviceHeaders, body: bytes });
  assert.equal(put.status, 201);
  const res = await fetch(`${baseUrl}/v1/publish`, {
    method: 'POST',
    headers: serviceHeaders,
    body: JSON.stringify({ game_id: gameId, developer_id: 'd4-dev', word, manifest_cid: cid, pkb_hash: 'h', ...extraBody }),
  });
  return { status: res.status, body: (await res.json()) as Record<string, unknown> };
}

// -- Ops read path -----------------------------------------------------------

function stubSource(rows: { events?: ModerationEventRow[]; cases?: ModerationCaseRow[]; fail?: boolean }): ModerationSource {
  return {
    async listEvents(limit: number) {
      if (rows.fail) throw new Error('store down');
      return (rows.events ?? []).slice(0, limit);
    },
    async listCases(limit: number) {
      if (rows.fail) throw new Error('store down');
      return (rows.cases ?? []).slice(0, limit);
    },
  };
}

test('the ops read routes are service-tier in the policy table', () => {
  const events = policyFor('GET', '/v1/moderation/events');
  const cases = policyFor('GET', '/v1/moderation/cases');
  const takedown = policyFor('POST', '/v1/games/SomeWord/takedown');
  assert.deepEqual(events, { auth: 'service', tier: 'default' });
  assert.deepEqual(cases, { auth: 'service', tier: 'default' });
  assert.deepEqual(takedown, { auth: 'service', tier: 'publish' });
});

test('ops reads refuse callers without the service token', async () => {
  const { baseUrl, teardown } = await boot();
  try {
    for (const path of ['/v1/moderation/events', '/v1/moderation/cases']) {
      const res = await fetch(`${baseUrl}${path}`);
      assert.equal(res.status, 401);
      assert.equal(((await res.json()) as { error: string }).error, 'unauthorized');
    }
  } finally {
    teardown();
  }
});

test('ops reads answer 503 fail-closed when no moderation source is configured', async () => {
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    for (const path of ['/v1/moderation/events', '/v1/moderation/cases']) {
      const res = await fetch(`${baseUrl}${path}`, { headers: serviceHeaders });
      assert.equal(res.status, 503);
      assert.equal(((await res.json()) as { error: string }).error, 'moderation_store_unavailable');
    }
  } finally {
    teardown();
  }
});

test('ops reads serve the source newest-first with the pinned JSON shapes', async () => {
  const events: ModerationEventRow[] = [
    {
      id: 2,
      source: 'portal_chat_flood',
      game_word: 'bakery',
      suspect_uids: [],
      suspect_usernames: ['amy'],
      evidence_row_id: null,
      category: 'spam',
      reason_code: 'MOD_SPAM',
      created_at: '2026-12-20T10:00:00.000Z',
    },
    {
      id: 1,
      source: 'portal_report_flood',
      game_word: 'arena',
      suspect_uids: [],
      suspect_usernames: ['badactor'],
      evidence_row_id: null,
      category: 'spam',
      reason_code: 'MOD_SPAM',
      created_at: '2026-12-20T09:00:00.000Z',
    },
  ];
  const cases: ModerationCaseRow[] = [
    {
      id: 7,
      subject: 'game:bakery',
      signal: 'player_report',
      detail: { evidence_type: 'chat_row', evidence: '42', reported_by: 'amy' },
      state: 'open',
      created_at: '2026-12-20T11:00:00.000Z',
    },
  ];
  const { baseUrl, serviceHeaders, teardown } = await boot({ moderationSource: stubSource({ events, cases }) });
  try {
    const eventsRes = await fetch(`${baseUrl}/v1/moderation/events`, { headers: serviceHeaders });
    assert.equal(eventsRes.status, 200);
    const eventsBody = (await eventsRes.json()) as { events: ModerationEventRow[] };
    assert.deepEqual(eventsBody.events.map((e) => e.id), [2, 1]); // newest-first
    assert.deepEqual(eventsBody.events[0], {
      id: 2,
      source: 'portal_chat_flood',
      game_word: 'bakery',
      suspect_uids: [],
      suspect_usernames: ['amy'],
      evidence_row_id: null,
      category: 'spam',
      reason_code: 'MOD_SPAM',
      created_at: '2026-12-20T10:00:00.000Z',
    });

    const casesRes = await fetch(`${baseUrl}/v1/moderation/cases`, { headers: serviceHeaders });
    assert.equal(casesRes.status, 200);
    const casesBody = (await casesRes.json()) as { cases: ModerationCaseRow[] };
    assert.deepEqual(casesBody.cases.map((c) => c.id), [7]);
    assert.equal(casesBody.cases[0].detail.evidence, '42');
    // No moderator-identity fields anywhere on the wire.
    assert.deepEqual(Object.keys(casesBody.cases[0]).sort(), ['created_at', 'detail', 'id', 'signal', 'state', 'subject']);
  } finally {
    teardown();
  }
});

test('ops reads: the limit param clamps, and a failed store is an honest 502', async () => {
  const events: ModerationEventRow[] = Array.from({ length: 5 }, (_, i) => ({
    id: i,
    source: 'portal_chat_flood',
    game_word: 'bakery',
    suspect_uids: [],
    suspect_usernames: ['amy'],
    evidence_row_id: null,
    category: 'spam',
    reason_code: 'MOD_SPAM',
    created_at: '2026-12-20T10:00:00.000Z',
  }));
  const { baseUrl, serviceHeaders, teardown } = await boot({ moderationSource: stubSource({ events, fail: false }) });
  try {
    const limited = await fetch(`${baseUrl}/v1/moderation/events?limit=2`, { headers: serviceHeaders });
    assert.equal(((await limited.json()) as { events: ModerationEventRow[] }).events.length, 2);
    const over = await fetch(`${baseUrl}/v1/moderation/events?limit=notanumber`, { headers: serviceHeaders });
    assert.equal(((await over.json()) as { events: ModerationEventRow[] }).events.length, 5);

    const failing = await boot({ moderationSource: stubSource({ fail: true }) });
    try {
      const res = await fetch(`${failing.baseUrl}/v1/moderation/cases`, { headers: failing.serviceHeaders });
      assert.equal(res.status, 502);
      assert.equal(((await res.json()) as { error: string }).error, 'moderation_store_read_failed');
    } finally {
      failing.teardown();
    }
  } finally {
    teardown();
  }
});

// -- Takedown route ----------------------------------------------------------

test('a service-token takedown excludes the game from catalog and manifest in the same transaction that appends the audit row', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    const pub = await publishGame(baseUrl, serviceHeaders, 'd4-takedown', 'D4Takedown');
    assert.equal(pub.status, 201);

    // Live before: catalog lists it, manifest resolves.
    const catBefore = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(((await catBefore.json()) as { games: unknown[] }).games.length, 1);
    assert.equal((await fetch(`${baseUrl}/v1/games/D4Takedown/manifest`)).status, 200);

    const td = await fetch(`${baseUrl}/v1/games/D4Takedown/takedown`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ reason: 'dmca', detail: 'notice 2026-12-20' }),
    });
    assert.equal(td.status, 200);
    const tdBody = (await td.json()) as Record<string, unknown>;
    assert.equal(tdBody.game_id, 'd4-takedown');
    assert.equal(tdBody.word, 'D4Takedown');
    assert.equal(tdBody.reason, 'dmca');
    assert.equal(tdBody.refund_basis_points, 8500);

    // Excluded after: catalog empty, manifest 404 — same transaction's reads.
    const catAfter = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(((await catAfter.json()) as { games: unknown[] }).games.length, 0);
    assert.equal((await fetch(`${baseUrl}/v1/games/D4Takedown/manifest`)).status, 404);

    // The audit sequence landed in the same commit: exactly one takedown row,
    // exactly one release_audit append, game flipped terminal.
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM takedowns').get() as { n: number }).n, 1);
    const row = db.prepare('SELECT reason, detail, actor_id, live_word FROM takedowns WHERE game_id = ?').get('d4-takedown') as {
      reason: string;
      detail: string;
      actor_id: string;
      live_word: string;
    };
    assert.equal(row.reason, 'dmca');
    assert.equal(row.detail, 'notice 2026-12-20');
    assert.equal(row.actor_id, 'operator');
    assert.equal(row.live_word, 'D4Takedown');
    const audit = db.prepare("SELECT action, from_word, actor_id, reason FROM release_audit WHERE game_id = ?").all('d4-takedown') as Array<{
      action: string;
      from_word: string;
      actor_id: string;
      reason: string;
    }>;
    assert.equal(audit.length, 1);
    assert.equal(audit[0].action, 'takedown');
    assert.equal(audit[0].from_word, 'D4Takedown');
    assert.equal(audit[0].actor_id, 'operator');
    assert.equal(audit[0].reason, 'dmca');
    assert.equal((db.prepare('SELECT status FROM games WHERE game_id = ?').get('d4-takedown') as { status: string }).status, 'taken_down');
  } finally {
    teardown();
  }
});

test('a takedown refuses invalid reasons with machine codes, and free text alone never removes a game', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    await publishGame(baseUrl, serviceHeaders, 'd4-reasons', 'D4Reasons');
    const res = await fetch(`${baseUrl}/v1/games/d4-reasons/takedown`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ reason: 'it looked fishy' }),
    });
    assert.equal(res.status, 400);
    const body = (await res.json()) as { error: string; allowed: string[] };
    assert.equal(body.error, 'unsupported_reason');
    assert.deepEqual(body.allowed, ['dmca', 'legal_order', 'tos_violation', 'malware', 'owner_request']);

    // Store-not-called: no takedowns row, no audit row, game still live.
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM takedowns').get() as { n: number }).n, 0);
    assert.equal((db.prepare("SELECT COUNT(*) AS n FROM release_audit WHERE action = 'takedown'").get() as { n: number }).n, 0);
    const cat = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(((await cat.json()) as { games: unknown[] }).games.length, 1);
  } finally {
    teardown();
  }
});

test('a takedown of an unknown game 404s with zero writes, and a second takedown of the same game is refused', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    const missing = await fetch(`${baseUrl}/v1/games/NeverWords/takedown`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ reason: 'malware' }),
    });
    assert.equal(missing.status, 404);
    assert.equal(((await missing.json()) as { error: string }).error, 'game_not_found');
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM takedowns').get() as { n: number }).n, 0);

    await publishGame(baseUrl, serviceHeaders, 'd4-once', 'D4Once');
    const first = await fetch(`${baseUrl}/v1/games/D4Once/takedown`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ reason: 'owner_request' }),
    });
    assert.equal(first.status, 200);
    const second = await fetch(`${baseUrl}/v1/games/D4Once/takedown`, {
      method: 'POST',
      headers: serviceHeaders,
      body: JSON.stringify({ reason: 'owner_request' }),
    });
    assert.equal(second.status, 409);
    assert.equal(((await second.json()) as { error: string }).error, 'already_taken_down');
    assert.equal((db.prepare("SELECT COUNT(*) AS n FROM release_audit WHERE action = 'takedown'").get() as { n: number }).n, 1);
  } finally {
    teardown();
  }
});

// -- Publish quarantine ------------------------------------------------------

test('a tier-2 flagged publish lands quarantined and is excluded from catalog and manifest', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    const res = await publishGame(baseUrl, serviceHeaders, 'd4-quarantine', 'D4Quarantined', {
      review_signals: { uses_exchange: true },
    });
    assert.equal(res.status, 201);
    assert.equal(res.body.status, 'quarantined');
    assert.deepEqual(res.body.review, { tier: 'tier2', reason: 'exchange' });

    // Excluded: no catalog row, manifest 404, release row present but not live.
    const cat = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(((await cat.json()) as { games: unknown[] }).games.length, 0);
    assert.equal((await fetch(`${baseUrl}/v1/games/D4Quarantined/manifest`)).status, 404);
    const release = db
      .prepare('SELECT status, position FROM releases WHERE game_id = ?')
      .get('d4-quarantine') as { status: string; position: number };
    assert.equal(release.status, 'quarantined');
    assert.equal(release.position, 1);
    const game = db
      .prepare('SELECT status, live_position FROM games WHERE game_id = ?')
      .get('d4-quarantine') as { status: string; live_position: number };
    assert.equal(game.status, 'quarantined');
    assert.equal(game.live_position, 0);
  } finally {
    teardown();
  }
});

test('tier-3 signals quarantine: report spike, prior violations, unclean scan', async () => {
  const { baseUrl, serviceHeaders, teardown, advanceAnHour } = await boot();
  try {
    const spike = await publishGame(baseUrl, serviceHeaders, 'd4-spike', 'D4Spike', {
      review_signals: { report_spike: true },
    });
    assert.equal(spike.body.status, 'quarantined');
    assert.deepEqual(spike.body.review, { tier: 'tier3', reason: 'report_spike' });

    advanceAnHour();
    const violation = await publishGame(baseUrl, serviceHeaders, 'd4-prior', 'D4Prior', {
      review_signals: { prior_violations: 1 },
    });
    assert.equal(violation.body.status, 'quarantined');
    assert.deepEqual(violation.body.review, { tier: 'tier3', reason: 'prior_violation' });

    advanceAnHour();
    const unclean = await publishGame(baseUrl, serviceHeaders, 'd4-unclean', 'D4Unclean', {
      review_signals: { clean_scan: false },
    });
    assert.equal(unclean.body.status, 'quarantined');
    assert.deepEqual(unclean.body.review, { tier: 'tier3', reason: 'unclean_submission' });
  } finally {
    teardown();
  }
});

test('a tier-1 (sensitive capabilities) submission quarantines too — the reference queues every non-tier-0 tier', async () => {
  const { baseUrl, serviceHeaders, teardown } = await boot();
  try {
    const res = await publishGame(baseUrl, serviceHeaders, 'd4-capabilities', 'D4Capabilities', {
      review_signals: { capabilities: 1 }, // capability_net
    });
    assert.equal(res.body.status, 'quarantined');
    assert.deepEqual(res.body.review, { tier: 'tier1', reason: 'sensitive_capabilities' });
  } finally {
    teardown();
  }
});

test('an operator publish (no declared signals) runs tier 0 and a later tier-0 publish takes the game live after a quarantine', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    // Quarantined first publish consumes position 1 without going live.
    const flagged = await publishGame(baseUrl, serviceHeaders, 'd4-recover', 'D4Recover', {
      review_signals: { uses_marketplace: true },
    });
    assert.equal(flagged.body.status, 'quarantined');
    assert.equal(flagged.body.position, 1);

    // The operator's clean publish of the same game: tier 0, live, next position.
    const clean = await publishGame(baseUrl, serviceHeaders, 'd4-recover', 'D4RecoverLive');
    assert.equal(clean.status, 201);
    assert.equal(clean.body.status, 'published');
    // The game row already exists (from the quarantined publish), so this is
    // a clean update — first_publish is registry-derived, never declared.
    assert.deepEqual(clean.body.review, { tier: 'tier0', reason: 'clean_update' });
    assert.equal(clean.body.position, 2); // max(position) + 1, no collision with the quarantined row

    const cat = await fetch(`${baseUrl}/v1/catalog`);
    const { games } = (await cat.json()) as { games: Array<{ game_id: string; live_word: string }> };
    assert.equal(games.length, 1);
    assert.equal(games[0].live_word, 'D4RecoverLive');
    assert.equal((await fetch(`${baseUrl}/v1/games/D4RecoverLive/manifest`)).status, 200);
    assert.equal(
      (db.prepare('SELECT COUNT(*) AS n FROM releases WHERE game_id = ? AND status = ?').get('d4-recover', 'quarantined') as { n: number }).n,
      1,
    );
  } finally {
    teardown();
  }
});

test('malformed review signals are refused with zero registry writes', async () => {
  const { baseUrl, db, serviceHeaders, teardown } = await boot();
  try {
    const res = await publishGame(baseUrl, serviceHeaders, 'd4-badsignals', 'D4BadSignals', {
      review_signals: { clean_scan: 'yes' },
    });
    assert.equal(res.status, 400);
    assert.deepEqual(res.body, { error: 'invalid_review_signals', field: 'clean_scan' });
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM games').get() as { n: number }).n, 0);
    assert.equal((db.prepare('SELECT COUNT(*) AS n FROM releases').get() as { n: number }).n, 0);
  } finally {
    teardown();
  }
});

// -- Pure routing parity with review_routing.hpp -----------------------------

test('routeSubmission precedence mirrors review_routing.hpp', () => {
  const base = {
    clean_scan: true,
    uses_marketplace: false,
    uses_exchange: false,
    stores_user_text: false,
    report_spike: false,
    capabilities: 0,
    prior_violations: 0,
    first_publish: true,
  };
  assert.deepEqual(routeSubmission(base), { tier: 'tier0', action: 'auto_publish', reason: 'clean_first_publish' });
  assert.deepEqual(routeSubmission({ ...base, first_publish: false }), { tier: 'tier0', action: 'auto_publish', reason: 'clean_update' });
  // Unclean scan beats everything (defense in depth).
  assert.deepEqual(routeSubmission({ ...base, clean_scan: false, report_spike: true }), { tier: 'tier3', action: 'queue', reason: 'unclean_submission' });
  // Tier 2 declarations route in the reference's declared order.
  assert.deepEqual(routeSubmission({ ...base, uses_marketplace: true, uses_exchange: true }), { tier: 'tier2', action: 'queue', reason: 'marketplace' });
  assert.deepEqual(routeSubmission({ ...base, uses_exchange: true, stores_user_text: true }), { tier: 'tier2', action: 'queue', reason: 'exchange' });
});
