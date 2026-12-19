import assert from 'node:assert/strict';
import { createHash } from 'node:crypto';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { createControlPlaneServer } from '../src/server.ts';
import { deriveServiceToken } from '../src/auth.ts';
import { makeFirebaseToken, stubGoogleCerts } from './support/firebase_test_tokens.ts';

test('PokoX Control Plane end-to-end API & invariants', async () => {
  const restoreCerts = stubGoogleCerts();
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-ctrl-'));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const ticketSecret = 'test_secret_123';
  const serviceHeaders = {
    'x-pokox-service-token': deriveServiceToken(ticketSecret),
  };
  const { server, db } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret,
  });

  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;

  try {
    // 1. Auth session (D1-d): a verified Firebase ID token mints the session
    // mapping; the bare-handle path is gone.
    const authRes = await fetch(`${baseUrl}/v1/auth/session`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-e2e-uid' })}`,
      },
      body: JSON.stringify({ handle: 'Mysti' }),
    });
    assert.equal(authRes.status, 200);
    const authJson = (await authRes.json()) as { user_id: string; session_token: string };
    assert.ok(authJson.user_id.startsWith('u_'));
    assert.ok(authJson.session_token.length > 10);

    // 2. Upload .pkx chunk to R2
    const chunkBytes = Buffer.from('PKX_MOCK_BUNDLE_V1');
    const cid = createHash('sha256').update(chunkBytes).digest('hex');
    const putRes = await fetch(`${baseUrl}/v1/chunks/${cid}`, {
      method: 'PUT',
      headers: serviceHeaders,
      body: chunkBytes,
    });
    assert.equal(putRes.status, 201);

    const getChunk = await fetch(`${baseUrl}/v1/chunks/${cid}`);
    assert.equal(getChunk.status, 200);
    assert.equal(Buffer.from(await getChunk.arrayBuffer()).toString('utf8'), 'PKX_MOCK_BUNDLE_V1');

    // 3. Publish first release with word 'publish' (allowed for first release)
    const pub1 = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({
        game_id: 'poko-arena',
        developer_id: 'dev_1',
        word: 'publish',
        manifest_cid: cid,
        pkb_hash: 'abc123',
      }),
    });
    assert.equal(pub1.status, 201);
    const pub1Json = (await pub1.json()) as { word_key: string; position: number };
    assert.equal(pub1Json.position, 1);

    // Second release reusing reserved 'publish' must fail
    const pubBad = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({
        game_id: 'poko-arena',
        developer_id: 'dev_1',
        word: 'publish',
        manifest_cid: cid,
        pkb_hash: 'abc123',
      }),
    });
    assert.equal(pubBad.status, 409);

    // Second release with 'SecretV1?' succeeds at position 2
    const pub2 = await fetch(`${baseUrl}/v1/publish`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({
        game_id: 'poko-arena',
        developer_id: 'dev_1',
        word: 'SecretV1?',
        manifest_cid: cid,
        pkb_hash: 'def456',
      }),
    });
    assert.equal(pub2.status, 201);
    const pub2Json = (await pub2.json()) as { word_key: string; position: number };
    assert.equal(pub2Json.position, 2);

    // 4. Catalog lists the game with live word 'SecretV1?'
    const catRes = await fetch(`${baseUrl}/v1/catalog`);
    assert.equal(catRes.status, 200);
    const catJson = (await catRes.json()) as { games: Array<{ game_id: string; live_word: string }> };
    assert.equal(catJson.games.length, 1);
    assert.equal(catJson.games[0].live_word, 'SecretV1?');

    // 5. Register authority slot & matchmake -> 30s HMAC ticket
    const slotRes = await fetch(`${baseUrl}/v1/slots/register`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: JSON.stringify({
        slot_id: 'slot_1',
        game_id: 'poko-arena',
        udp_port: 7777,
        ws_port: 7778,
      }),
    });
    assert.equal(slotRes.status, 200);

    const mmRes = await fetch(`${baseUrl}/v1/matchmake`, {
      method: 'POST',
      headers: {
        'content-type': 'application/json',
        authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-e2e-uid' })}`,
      },
      body: JSON.stringify({ game_id: 'poko-arena', word_key: pub2Json.word_key }),
    });
    assert.equal(mmRes.status, 200);
    const mmJson = (await mmRes.json()) as { mac: string; expires_at: number; issued_at: number };
    assert.equal(mmJson.expires_at - mmJson.issued_at, 30);
    assert.equal(mmJson.mac.length, 16);

    // 6. Double-entry ledger commit + idempotent replay + conservation
    const commitBody = JSON.stringify({
      from_account: 'treasury',
      to_account: authJson.user_id,
      amount: 250,
      reason: 'arena_win',
      idem_key: 'idem_001',
    });
    const c1 = await fetch(`${baseUrl}/v1/internal/commit`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: commitBody,
    });
    assert.equal(c1.status, 201);

    const c2 = await fetch(`${baseUrl}/v1/internal/commit`, {
      method: 'POST',
      headers: { 'content-type': 'application/json', ...serviceHeaders },
      body: commitBody,
    });
    assert.equal(c2.status, 200);
    const c2Json = (await c2.json()) as { idempotent_replay: boolean };
    assert.equal(c2Json.idempotent_replay, true);

    const wRes = await fetch(`${baseUrl}/v1/wallet/${authJson.user_id}`, {
      headers: { authorization: `Bearer ${makeFirebaseToken({ sub: 'fb-e2e-uid' })}` },
    });
    const wJson = (await wRes.json()) as { balance_pokoins: number };
    assert.equal(wJson.balance_pokoins, 250);

    // Conservation check: sum across all accounts == 0
    const sumRow = db.prepare('SELECT SUM(delta_pokoins) AS total FROM local_ledger').get() as { total: number };
    assert.equal(sumRow.total, 0);
  } finally {
    server.close();
    db.close();
    rmSync(tempRoot, { recursive: true, force: true });
    restoreCerts();
  }
});
