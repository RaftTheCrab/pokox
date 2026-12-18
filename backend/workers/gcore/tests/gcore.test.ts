import assert from 'node:assert/strict';
import test from 'node:test';
import {
  buildEdgeSecurityHeaders,
  createGcoreConfigFromEnv,
  extractEdgeClientIp,
  GcoreCdnClient,
  signGcoreSecureUrl,
  verifyGcoreSecureUrl,
} from '../src/gcore.ts';

test('createGcoreConfigFromEnv loads GCORE_* variables', () => {
  const cfg = createGcoreConfigFromEnv({
    GCORE_API_TOKEN: 'tok_abc',
    GCORE_CDN_RESOURCE_ID: '12345',
    GCORE_CDN_DOMAIN: 'cdn.pokox.dpdns.org',
    GCORE_SECURE_TOKEN_SECRET: 'sec_xyz',
  });
  assert.equal(cfg.apiToken, 'tok_abc');
  assert.equal(cfg.cdnResourceId, '12345');
  assert.equal(cfg.apiBaseUrl, 'https://api.gcore.com');

  assert.throws(() => createGcoreConfigFromEnv({}), /missing_gcore_api_token/);
});

test('signGcoreSecureUrl and verifyGcoreSecureUrl validate signature, expiry, and IP', () => {
  const secret = 'gcore_secret_key';
  const signed = signGcoreSecureUrl({
    path: 'chunks/abc123.pkx',
    secret,
    expiresAtSec: 2_000_000_000,
    domain: 'cdn.pokox.dpdns.org',
    clientIp: '203.0.113.10',
  });

  assert.ok(signed.startsWith('https://cdn.pokox.dpdns.org/chunks/abc123.pkx?md5='));
  assert.equal(
    verifyGcoreSecureUrl(signed, secret, { nowSec: 1_900_000_000, clientIp: '203.0.113.10' }),
    true,
  );
  // Expired
  assert.equal(
    verifyGcoreSecureUrl(signed, secret, { nowSec: 2_000_000_001, clientIp: '203.0.113.10' }),
    false,
  );
  // Wrong IP
  assert.equal(
    verifyGcoreSecureUrl(signed, secret, { nowSec: 1_900_000_000, clientIp: '203.0.113.99' }),
    false,
  );
  // Wrong secret
  assert.equal(
    verifyGcoreSecureUrl(signed, 'wrong_secret', { nowSec: 1_900_000_000, clientIp: '203.0.113.10' }),
    false,
  );
});

test('extractEdgeClientIp and buildEdgeSecurityHeaders work as expected', () => {
  assert.equal(extractEdgeClientIp({ 'x-real-ip': '198.51.100.1' }), '198.51.100.1');
  assert.equal(extractEdgeClientIp({ 'x-forwarded-for': '198.51.100.2, 10.0.0.1' }), '198.51.100.2');
  assert.equal(extractEdgeClientIp({}), null);

  const headers = buildEdgeSecurityHeaders();
  assert.equal(headers['x-frame-options'], 'DENY');
  assert.equal(headers['x-content-type-options'], 'nosniff');
});

test('GcoreCdnClient sends APIKey auth and normalized purge paths', async () => {
  const calls: Array<{ url: string; method: string; auth: string | null; body: string | undefined }> = [];
  const mockFetch = async (url: string, init?: RequestInit): Promise<Response> => {
    const headers = new Headers(init?.headers);
    calls.push({
      url,
      method: init?.method ?? 'GET',
      auth: headers.get('authorization'),
      body: typeof init?.body === 'string' ? init.body : undefined,
    });
    return new Response(JSON.stringify({ status: 'ok' }), {
      status: 200,
      headers: { 'content-type': 'application/json' },
    });
  };

  const client = new GcoreCdnClient({ apiToken: 'gcore_tok', cdnResourceId: '9876' }, mockFetch);
  await client.purgeReleaseArtifacts('poko-arena', 'arena');

  assert.equal(calls.length, 1);
  assert.equal(calls[0].method, 'POST');
  assert.equal(calls[0].url, 'https://api.gcore.com/cdn/resources/9876/purge');
  assert.equal(calls[0].auth, 'APIKey gcore_tok');
  assert.deepEqual(JSON.parse(calls[0].body ?? '{}'), {
    paths: ['/v1/catalog', '/v1/games/poko-arena/manifest', '/w/arena'],
  });

  await client.getResourceStatus();
  assert.equal(calls[1].method, 'GET');
  assert.equal(calls[1].url, 'https://api.gcore.com/cdn/resources/9876');
});
