import assert from 'node:assert/strict';
import test from 'node:test';
import {
  AblyRestClient,
  buildPokoCapabilities,
  createAblyConfigFromEnv,
  createAblyTokenRequest,
  parseAblyApiKey,
  verifyAblyTokenRequestMac,
} from '../src/ably.ts';

const SAMPLE_KEY = 'app123.key456:superSecretValue789';

test('parseAblyApiKey parses valid keys and rejects malformed ones', () => {
  const parsed = parseAblyApiKey(SAMPLE_KEY);
  assert.equal(parsed.appId, 'app123');
  assert.equal(parsed.keyId, 'key456');
  assert.equal(parsed.keyName, 'app123.key456');
  assert.equal(parsed.keySecret, 'superSecretValue789');

  assert.throws(() => parseAblyApiKey('missingcolon'), /invalid_ably_api_key_format/);
  assert.throws(() => parseAblyApiKey('nodot:secret'), /invalid_ably_key_name/);
});

test('createAblyConfigFromEnv reads ABLY_* variables', () => {
  const cfg = createAblyConfigFromEnv({
    ABLY_API_KEY: SAMPLE_KEY,
    ABLY_REST_URL: 'https://rest.ably.io/',
    ABLY_DEFAULT_TTL_MS: '120000',
  });
  assert.equal(cfg.apiKey, SAMPLE_KEY);
  assert.equal(cfg.defaultTtlMs, 120000);

  assert.throws(() => createAblyConfigFromEnv({}), /missing_ably_api_key/);
});

test('buildPokoCapabilities enforces least-privilege per role', () => {
  const playerCaps = buildPokoCapabilities('player', 'u_1', { partyId: 'p_99' });
  assert.deepEqual(playerCaps['match:queue:u_1'], ['subscribe']);
  assert.deepEqual(playerCaps['party:p_99'], ['publish', 'subscribe', 'presence']);
  assert.equal(playerCaps['match:*'], undefined);

  const devCaps = buildPokoCapabilities('developer', 'dev_7');
  assert.deepEqual(devCaps['publish:status:dev_7'], ['subscribe']);

  const serverCaps = buildPokoCapabilities('server', 'srv_0');
  assert.deepEqual(serverCaps['match:*'], ['publish', 'subscribe', 'presence']);
});

test('createAblyTokenRequest signs and verifies MAC in constant time', () => {
  const caps = buildPokoCapabilities('player', 'u_42');
  const req = createAblyTokenRequest(
    { apiKey: SAMPLE_KEY },
    { clientId: 'u_42', capabilities: caps, ttlMs: 60_000, timestampMs: 1_700_000_000_000, nonce: 'n1' },
  );

  assert.equal(req.keyName, 'app123.key456');
  assert.equal(req.ttl, 60_000);
  assert.equal(req.clientId, 'u_42');
  assert.equal(verifyAblyTokenRequestMac({ apiKey: SAMPLE_KEY }, req), true);

  const tampered = { ...req, clientId: 'u_99' };
  assert.equal(verifyAblyTokenRequestMac({ apiKey: SAMPLE_KEY }, tampered), false);
});

test('AblyRestClient publishes messages and queries presence with Basic auth', async () => {
  const calls: Array<{ url: string; method: string; auth: string | null; body: string | undefined }> = [];
  const mockFetch = async (url: string, init?: RequestInit): Promise<Response> => {
    const headers = new Headers(init?.headers);
    calls.push({
      url,
      method: init?.method ?? 'GET',
      auth: headers.get('authorization'),
      body: typeof init?.body === 'string' ? init.body : undefined,
    });
    return new Response(JSON.stringify({ messageId: 'msg_1' }), {
      status: 201,
      headers: { 'content-type': 'application/json' },
    });
  };

  const client = new AblyRestClient({ apiKey: SAMPLE_KEY }, mockFetch);
  const res = (await client.publish('match:queue:u_42', 'slot_ready', { slot_id: 's_1' })) as { messageId: string };
  assert.equal(res.messageId, 'msg_1');
  assert.equal(calls.length, 1);
  assert.equal(calls[0].method, 'POST');
  assert.equal(calls[0].url, 'https://rest.ably.io/channels/match%3Aqueue%3Au_42/messages');
  assert.ok(calls[0].auth?.startsWith('Basic '));
  assert.deepEqual(JSON.parse(calls[0].body ?? '{}'), {
    name: 'slot_ready',
    data: { slot_id: 's_1' },
  });

  await client.getPresence('presence:lobby');
  assert.equal(calls[1].method, 'GET');
  assert.equal(calls[1].url, 'https://rest.ably.io/channels/presence%3Alobby/presence');
});
