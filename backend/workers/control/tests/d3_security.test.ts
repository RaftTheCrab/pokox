// P6 D3 — security P0 fixes and P5 hardening gaps, probed on the real
// routes: the wallet IDOR (owner-only), the internal/commit gates (velocity,
// P2P, length caps), the refuse-to-boot posture, verified-by-default Postgres
// TLS, the pinned quarantine posture, and the enforced release_audit
// immutability. Same harness as control_plane.test.ts: in-process server on
// port 0, real Firebase-shaped tokens, real fetch.
import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer, pgTlsOptions, resolveBootSecret } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { makeFirebaseToken, stubGoogleCerts } from './support/firebase_test_tokens.ts';

const ALICE = 'fb-alice-uid';
const BOB = 'fb-bob-uid';

function accountFor(sub: string): string {
  return `u_${createHash('sha256').update(sub).digest('hex').slice(0, 12)}`;
}

async function boot() {
  const restoreCerts = stubGoogleCerts();
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-d3-'));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const ticketSecret = 'd3_test_secret';
  const serviceHeaders = { 'x-pokox-service-token': deriveServiceToken(ticketSecret) };
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret,
  });
  await new Promise<void>((k) => server.listen(0, '127.0.0.1', k));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;
  const playerHeaders = (sub: string) => ({
    'content-type': 'application/json',
    authorization: `Bearer ${makeFirebaseToken({ sub })}`,
  });
  return {
    server,
    db,
    baseUrl,
    serviceHeaders,
    playerHeaders,
    async close() {
      server.close();
      db.close();
      restoreCerts();
      rmSync(tempRoot, { recursive: true, force: true });
    },
  };
}

test('wallet read is owner-only (P0-3)', async () => {
  const h = await boot();
  try {
    // Seed Alice's balance the way the host would: a treasury payout.
    const aliceAccount = accountFor(ALICE);
    const seed = await fetch(`${h.baseUrl}/v1/internal/commit`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...h.serviceHeaders },
      body: JSON.stringify({ from_account: 'treasury', to_account: aliceAccount, amount: 42, idem_key: 'seed-alice' }),
    });
    assert.equal(seed.status, 201);

    // The owner, by account id and by Firebase subject, reads their wallet.
    const own = await fetch(`${h.baseUrl}/v1/wallet/${aliceAccount}`, {
      headers: h.playerHeaders(ALICE),
    });
    assert.equal(own.status, 200);
    const ownJson = (await own.json()) as { balance_pokoins: number };
    assert.equal(ownJson.balance_pokoins, 42);
    const ownBySub = await fetch(`${h.baseUrl}/v1/wallet/${ALICE}`, { headers: h.playerHeaders(ALICE) });
    assert.equal(ownBySub.status, 200);

    // Any other player's balance is refused — by id and by subject.
    const otherId = await fetch(`${h.baseUrl}/v1/wallet/${accountFor(BOB)}`, {
      headers: h.playerHeaders(ALICE),
    });
    assert.equal(otherId.status, 403);
    assert.equal(((await otherId.json()) as { error: string }).error, 'wallet_owner_mismatch');
    const otherSub = await fetch(`${h.baseUrl}/v1/wallet/${BOB}`, { headers: h.playerHeaders(ALICE) });
    assert.equal(otherSub.status, 403);
    assert.equal(((await otherSub.json()) as { error: string }).error, 'wallet_owner_mismatch');

    // The service-token override stays the one cross-account path.
    const service = await fetch(`${h.baseUrl}/v1/wallet/${aliceAccount}`, {
      headers: h.serviceHeaders,
    });
    assert.equal(service.status, 200);
  } finally {
    await h.close();
  }
});

test('internal/commit runs the velocity and P2P rules with bounded metadata (P0-4)', async () => {
  const h = await boot();
  try {
    const commit = (body: Record<string, unknown>) =>
      fetch(`${h.baseUrl}/v1/internal/commit`, {
        method: 'POST',
        headers: { 'content-type': 'application/json', ...h.serviceHeaders },
        body: JSON.stringify(body),
      });

    // A player→player move is a P2P transfer: refused, zero rows.
    const p2p = await commit({ from_account: accountFor(ALICE), to_account: accountFor(BOB), amount: 5, idem_key: 'p2p-1' });
    assert.equal(p2p.status, 403);
    assert.equal(((await p2p.json()) as { error: string }).error, 'p2p_transfer_blocked');

    // Length caps on the metadata fields.
    const longReason = await commit({
      from_account: 'treasury',
      to_account: accountFor(ALICE),
      amount: 1,
      reason: 'x'.repeat(129),
      idem_key: 'cap-1',
    });
    assert.equal(longReason.status, 400);
    const longIdem = await commit({
      from_account: 'treasury',
      to_account: accountFor(ALICE),
      amount: 1,
      idem_key: 'k'.repeat(129),
    });
    assert.equal(longIdem.status, 400);

    // Velocity: the paying account rides the daily tx limit. Seeded at the
    // db level (1000 distinct txs today), so the probe stays under the
    // service token's 30/min rate tier — the gate reads the ledger itself.
    const badIdem = await commit({ from_account: 'faucet', to_account: accountFor(ALICE), amount: 1, idem_key: '' });
    assert.equal(badIdem.status, 400); // idem_key required, sanity
    const seed = h.db.prepare(
      'INSERT INTO local_ledger (tx_id, account_id, delta_pokoins, reason, idem_key, created_at) VALUES (?, ?, ?, ?, ?, ?)',
    );
    const dayStart = Math.floor(Date.now() / 1000) - (Math.floor(Date.now() / 1000) % 86400);
    for (let i = 0; i < 1000; ++i) {
      seed.run(`seedtx_${i}`, 'faucet', -1, 'seed', `seed-idem-${i}`, dayStart + 1);
      seed.run(`seedtx_${i}`, `u_vel_${i}`, 1, 'seed', `seed-idem-${i}`, dayStart + 1);
    }
    const over = await commit({ from_account: 'faucet', to_account: accountFor(ALICE), amount: 1, idem_key: 'vel-1000' });
    assert.equal(over.status, 403);
    assert.equal(((await over.json()) as { error: string }).error, 'daily_tx_limit');

    // A different paying account keeps its own budget — the rule is
    // per-account, not per-service-token.
    const otherFaucet = await commit({ from_account: 'treasury', to_account: accountFor(ALICE), amount: 1, idem_key: 'other-faucet' });
    assert.equal(otherFaucet.status, 201);
  } finally {
    await h.close();
  }
});

test('boot refuses without POKO_TICKET_SECRET unless dev mode is explicit (P0-2)', async () => {
  // The pure posture first.
  assert.deepEqual(resolveBootSecret({}), { ok: false, error: 'missing_secret' });
  const dev = resolveBootSecret({ POKOX_DEV_MODE: '1' });
  assert(dev.ok && dev.devDefault && dev.secret === 'dev_local_secret_change_me');
  const set = resolveBootSecret({ POKO_TICKET_SECRET: 'real' });
  assert(set.ok && !set.devDefault && set.secret === 'real');

  // And the real entrypoint: no secret, no flag -> exit 2, never a silent
  // dev boot. (Dev-mode boot itself is covered by the pure posture above;
  // spawning it would leave a listener to clean up.)
  const entrypoint = join(import.meta.dirname, '../src/server.ts');
  const run = spawnSync(process.execPath, [entrypoint], {
    env: { ...process.env, POKO_TICKET_SECRET: '', POKOX_DEV_MODE: '', PORT: '0' },
    encoding: 'utf8',
  });
  assert.equal(run.status, 2, `refusal must exit 2, got ${run.status}; entrypoint: ${entrypoint}; stderr: ${run.stderr}`);
  assert.match(run.stderr, /POKO_TICKET_SECRET/);
});

test('Postgres TLS is verified by default; only an explicit DSN opts out (P1-2)', () => {
  const verified = pgTlsOptions('postgres://u:p@h:5432/db');
  assert.deepEqual(verified, { ssl: { rejectUnauthorized: true }, verificationDisabled: false });
  const disabled = pgTlsOptions('postgres://u:p@h:5432/db?sslmode=disable');
  assert.deepEqual(disabled, { ssl: undefined, verificationDisabled: true });
});

test('quarantine posture pinned: self-declared signals route exactly as declared (P0-5)', async () => {
  const h = await boot();
  try {
    const chunkBytes = Buffer.from('PKX_D3_QUARANTINE');
    const cid = createHash('sha256').update(chunkBytes).digest('hex');
    const put = await fetch(`${h.baseUrl}/v1/chunks/${cid}`, {
      method: 'PUT',
      headers: h.serviceHeaders,
      body: chunkBytes,
    });
    assert.equal(put.status, 201);
    const publish = (game: string, word: string, reviewSignals?: Record<string, unknown>) =>
      fetch(`${h.baseUrl}/v1/publish`, {
        method: 'POST',
        headers: { 'content-type': 'application/json', ...h.serviceHeaders },
        body: JSON.stringify({
          game_id: game,
          developer_id: 'dev_d3',
          word,
          manifest_cid: cid,
          pkb_hash: 'hash',
          ...(reviewSignals ? { review_signals: reviewSignals } : {}),
        }),
      });

    // The operator CLI's posture: signals omitted -> tier 0 -> live.
    await publish('g-live', 'LiveOne');
    const cat = (await (await fetch(`${h.baseUrl}/v1/catalog`)).json()) as { games: Array<{ game_id: string }> };
    assert.ok(cat.games.some((g) => g.game_id === 'g-live'), 'an operator publish (no signals) is live');

    // A flagged submission never goes live, whatever the publisher declares.
    await publish('g-flagged', 'FlagOne', { clean_scan: false });
    const flaggedCat = (await (await fetch(`${h.baseUrl}/v1/catalog`)).json()) as { games: Array<{ game_id: string }> };
    assert.ok(!flaggedCat.games.some((g) => g.game_id === 'g-flagged'), 'a clean_scan:false publish is quarantined, not live');
  } finally {
    await h.close();
  }
});

test('release_audit is append-only, enforced (P5 gap 1)', async () => {
  const h = await boot();
  try {
    h.db
      .prepare(
        "INSERT INTO release_audit (game_id, action, from_word, to_word, actor_id, reason, at) VALUES ('g-1', 'publish', '', 'alpha', 'operator', 'first', 1)",
      )
      .run();
    assert.throws(() => h.db.prepare('UPDATE release_audit SET reason = ?').run('rewritten'));
    assert.throws(() => h.db.prepare('DELETE FROM release_audit').run());
    // The insert path stays open and the row survived the refusals.
    const row = h.db.prepare('SELECT reason FROM release_audit').get() as { reason: string };
    assert.equal(row.reason, 'first');
  } finally {
    await h.close();
  }
});
