import assert from 'node:assert/strict';
import { mkdtempSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import test from 'node:test';
import { PresenceTtlStore } from '../src/presence-store.ts';
import { createControlPlaneServer } from '../src/server.ts';

test('presence TTL store expires entries after 60s', () => {
  let now = 1_000_000;
  const store = new PresenceTtlStore(60, () => now);

  store.upsert('alice', 'online', null);
  assert.equal(store.get(['alice']).length, 1);

  now += 59;
  assert.equal(store.get(['alice']).length, 1, 'still live at 59s');

  now += 2; // 61s after the push
  assert.deepEqual(store.get(['alice']), [], 'expired at 61s');
});

test('presence TTL store refreshes last_seen on re-push', () => {
  let now = 1_000_000;
  const store = new PresenceTtlStore(60, () => now);

  store.upsert('alice', 'online', null);
  now += 45;
  store.upsert('alice', 'in-game', 'poko-arena');
  now += 45; // 45s after the refresh, 90s after the first push
  const rows = store.get(['alice']);
  assert.equal(rows.length, 1, 'refresh keeps the entry alive');
  assert.equal(rows[0].state, 'in-game');
  assert.equal(rows[0].game_id, 'poko-arena');
});

test('presence TTL store returns only requested users', () => {
  const store = new PresenceTtlStore(60, () => 1_000_000);
  store.upsert('alice', 'online', null);
  store.upsert('bob', 'in-game', 'demo-game');

  const rows = store.get(['bob']);
  assert.equal(rows.length, 1);
  assert.equal(rows[0].user_id, 'bob');
  assert.deepEqual(store.get(['unknown']), []);
});

test('POST /v1/presence accepts a push and GET returns it', async () => {
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-presence-'));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const { server } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret: 'presence_test_secret',
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;

  try {
    const push = await fetch(`${baseUrl}/v1/presence`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ user_id: 'alice', state: 'in-game', game_id: 'poko-arena' }),
    });
    assert.equal(push.status, 200);

    const query = await fetch(`${baseUrl}/v1/presence?users=alice,ghost`);
    assert.equal(query.status, 200);
    const rows = (await query.json()) as Array<{ user_id: string; state: string; game_id: string | null }>;
    assert.equal(rows.length, 1, 'only the pushed user comes back');
    assert.equal(rows[0].user_id, 'alice');
    assert.equal(rows[0].state, 'in-game');
    assert.equal(rows[0].game_id, 'poko-arena');
  } finally {
    server.close();
    rmSync(tempRoot, { recursive: true, force: true });
  }
});

test('POST /v1/presence rejects invalid payloads', async () => {
  const tempRoot = mkdtempSync(join(tmpdir(), 'poko-presence-'));
  const d1Dir = join(process.cwd(), 'backend', 'storage', 'd1', 'schema');
  const { server } = createControlPlaneServer({
    r2Dir: join(tempRoot, 'r2'),
    d1SchemaDir: d1Dir,
    ticketSecret: 'presence_test_secret',
  });
  await new Promise<void>((resolve) => server.listen(0, '127.0.0.1', resolve));
  const addr = server.address();
  assert(addr && typeof addr !== 'string');
  const baseUrl = `http://127.0.0.1:${addr.port}`;

  try {
    const badState = await fetch(`${baseUrl}/v1/presence`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ user_id: 'alice', state: 'away' }),
    });
    assert.equal(badState.status, 400);

    const noUser = await fetch(`${baseUrl}/v1/presence`, {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ state: 'online' }),
    });
    assert.equal(noUser.status, 400);
  } finally {
    server.close();
    rmSync(tempRoot, { recursive: true, force: true });
  }
});
