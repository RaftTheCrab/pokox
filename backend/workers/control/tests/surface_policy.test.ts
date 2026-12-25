import assert from 'node:assert/strict';
import type { IncomingMessage } from 'node:http';
import { test } from 'node:test';
import { deriveServiceToken } from '../src/auth.ts';
import {
  CALLER_SURFACE_HEADER,
  enforceRoutePolicy,
  parseCallerSurface,
  policyFor,
} from '../src/guard.ts';
import { RateLimitStore } from '../src/rate-limit.ts';
import { deriveSubIdentityKey, SubIdentityVerifier } from '../src/sub-identity.ts';

function fakeReq(headers: Record<string, string> = {}): IncomingMessage {
  return {
    headers,
    socket: { remoteAddress: '127.0.0.1' },
  } as unknown as IncomingMessage;
}

function makeCtx() {
  const secret = 'surface_test_secret';
  return {
    serviceToken: deriveServiceToken(secret),
    rateLimits: new RateLimitStore(),
    nowMs: 1_700_000_000_000,
    subIdentities: new SubIdentityVerifier(deriveSubIdentityKey(secret)),
  };
}

test('parseCallerSurface normalizes known surfaces and falls back to unknown', () => {
  assert.equal(parseCallerSurface('web'), 'web');
  assert.equal(parseCallerSurface('CLIENT'), 'client');
  assert.equal(parseCallerSurface(' Studio '), 'studio');
  assert.equal(parseCallerSurface('service'), 'service');
  assert.equal(parseCallerSurface('mobile-unknown'), 'unknown');
  assert.equal(parseCallerSurface(undefined), 'unknown');
});

test('web and studio cannot redeem launch handles to join games; client can', async () => {
  const ctx = makeCtx();

  const webRes = await enforceRoutePolicy(
    fakeReq({ [CALLER_SURFACE_HEADER]: 'web', 'x-pokox-service-token': ctx.serviceToken }),
    'POST',
    '/v1/tickets/exchange',
    ctx,
  );
  assert.equal(webRes.kind, 'rejected');
  assert.equal(webRes.status, 403);
  assert.equal(webRes.body.error, 'surface_forbidden');

  const studioRes = await enforceRoutePolicy(
    fakeReq({ [CALLER_SURFACE_HEADER]: 'studio', 'x-pokox-service-token': ctx.serviceToken }),
    'POST',
    '/v1/tickets/exchange',
    ctx,
  );
  assert.equal(studioRes.kind, 'rejected');
  assert.equal(studioRes.status, 403);

  const clientRes = await enforceRoutePolicy(
    fakeReq({ [CALLER_SURFACE_HEADER]: 'client', 'x-pokox-service-token': ctx.serviceToken }),
    'POST',
    '/v1/tickets/exchange',
    ctx,
  );
  assert.equal(clientRes.kind, 'allowed');
  assert.equal(clientRes.surface, 'client');
});

test('web and client cannot publish bundles or upload chunks; studio can', async () => {
  const ctx = makeCtx();
  const cid = 'a'.repeat(64);

  for (const [method, path] of [
    ['POST', '/v1/publish'],
    ['PUT', `/v1/chunks/${cid}`],
  ] as const) {
    for (const surface of ['web', 'client'] as const) {
      const res = await enforceRoutePolicy(
        fakeReq({ [CALLER_SURFACE_HEADER]: surface, 'x-pokox-service-token': ctx.serviceToken }),
        method,
        path,
        ctx,
      );
      assert.equal(res.kind, 'rejected');
      assert.equal(res.status, 403);
      assert.equal(res.body.error, 'surface_forbidden');
    }

    const studioRes = await enforceRoutePolicy(
      fakeReq({ [CALLER_SURFACE_HEADER]: 'studio', 'x-pokox-service-token': ctx.serviceToken }),
      method,
      path,
      ctx,
    );
    assert.equal(studioRes.kind, 'allowed');
    assert.equal(studioRes.surface, 'studio');
  }
});

test('shared read routes stay open across web, client, and studio', async () => {
  const ctx = makeCtx();
  assert.equal(policyFor('GET', '/v1/catalog')?.allowedSurfaces, undefined);
  assert.equal(policyFor('GET', '/v1/games/bakery/manifest')?.allowedSurfaces, undefined);

  for (const surface of ['web', 'client', 'studio'] as const) {
    const res = await enforceRoutePolicy(
      fakeReq({ [CALLER_SURFACE_HEADER]: surface }),
      'GET',
      '/v1/catalog',
      ctx,
    );
    assert.equal(res.kind, 'allowed');
    assert.equal(res.surface, surface);
  }
});

test('omitting x-pokox-surface remains backward-compatible for legacy callers', async () => {
  const ctx = makeCtx();
  const res = await enforceRoutePolicy(
    fakeReq({ 'x-pokox-service-token': ctx.serviceToken }),
    'POST',
    '/v1/tickets/exchange',
    ctx,
  );
  assert.equal(res.kind, 'allowed');
  assert.equal(res.surface, 'unknown');
});

test('studio keys are allowed on web and studio, blocked on player client', async () => {
  const ctx = makeCtx();

  const clientRes = await enforceRoutePolicy(
    fakeReq({ [CALLER_SURFACE_HEADER]: 'client', 'x-pokox-service-token': ctx.serviceToken }),
    'POST',
    '/v1/studio/keys',
    ctx,
  );
  assert.equal(clientRes.kind, 'rejected');
  assert.equal(clientRes.status, 403);
  assert.equal(clientRes.body.error, 'surface_forbidden');

  for (const surface of ['web', 'studio'] as const) {
    const allowedRes = await enforceRoutePolicy(
      fakeReq({ [CALLER_SURFACE_HEADER]: surface, 'x-pokox-service-token': ctx.serviceToken }),
      'GET',
      '/v1/studio/keys',
      ctx,
    );
    assert.equal(allowedRes.kind, 'allowed');
    assert.equal(allowedRes.surface, surface);
  }
});

test('malformed or comma-joined x-pokox-surface is rejected with 403', async () => {
  const ctx = makeCtx();
  const res = await enforceRoutePolicy(
    fakeReq({ [CALLER_SURFACE_HEADER]: 'web,client', 'x-pokox-service-token': ctx.serviceToken }),
    'POST',
    '/v1/tickets/exchange',
    ctx,
  );
  assert.equal(res.kind, 'rejected');
  assert.equal(res.status, 403);
  assert.equal(res.body.error, 'invalid_surface');
});

test('oversized Authorization header is rejected with 401 before verifier call', async () => {
  const ctx = makeCtx();
  const res = await enforceRoutePolicy(
    fakeReq({ authorization: `Bearer ${'a'.repeat(5000)}` }),
    'GET',
    '/v1/player/messages',
    ctx,
  );
  assert.equal(res.kind, 'rejected');
  assert.equal(res.status, 401);
  assert.equal(res.body.error, 'unauthorized');
});

test('chunk uploads use the chunk_upload tier separate from publish', () => {
  const cid = 'a'.repeat(64);
  assert.equal(policyFor('PUT', `/v1/chunks/${cid}`)?.tier, 'chunk_upload');
  assert.equal(policyFor('POST', '/v1/publish')?.tier, 'publish');
});
