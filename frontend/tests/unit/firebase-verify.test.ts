// OD-8 D2 — Verifier unit tests: the accept/reject matrix. Signing uses a
// locally generated RSA keypair, so no network is needed; the JWKS fetch is
// mocked to return the matching public key (SPKI PEM) under the token's kid.
// Proves: valid token accepted; expired, wrong-audience, wrong-issuer,
// bad-signature, malformed, and missing tokens rejected with their distinct
// codes — every rejection before any session could be issued.
import { beforeEach, describe, expect, it, vi } from 'vitest';
import { generateKeyPairSync, type KeyObject } from 'node:crypto';

// -- RSA test key + SPKI PEM --------------------------------------------------

const { publicKey, privateKey } = generateKeyPairSync('rsa', { modulusLength: 2048 });

function spkiPem(key: KeyObject): string {
  return key.export({ type: 'spki', format: 'pem' }).toString();
}

const KID = 'test-key-1';

function b64url(input: Buffer | string): string {
  return Buffer.from(input).toString('base64url');
}

interface TestClaims {
  iss: string;
  aud: string;
  sub: string;
  exp: number;
  iat: number;
  email?: string;
}

async function makeToken(claims: TestClaims, signWith: KeyObject = privateKey): Promise<string> {
  const header = b64url(JSON.stringify({ alg: 'RS256', kid: KID, typ: 'JWT' }));
  const payload = b64url(JSON.stringify(claims));
  const signature = b64url(
    require('node:crypto').sign('sha256', Buffer.from(`${header}.${payload}`), {
      key: signWith,
      padding: require('node:crypto').constants.RSA_PKCS1_PADDING,
    }),
  );
  return `${header}.${payload}.${signature}`;
}

const baseClaims: TestClaims = {
  iss: 'https://securetoken.google.com/test-project',
  aud: 'test-project',
  sub: 'test-firebase-uid-123',
  exp: Math.floor(Date.now() / 1000) + 3600,
  iat: Math.floor(Date.now() / 1000) - 60,
  email: 'player@example.com',
};

vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: async () => ({ rows: [], rowCount: 0 }) }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
}));

// Mock Google's cert metadata: one SPKI PEM under the test kid.
vi.mock('global-fetch', () => ({}));
const fetchMock = vi.fn(async () => ({
  ok: true,
  status: 200,
  json: async () => ({ [KID]: spkiPem(publicKey) }),
}));
vi.stubGlobal('fetch', fetchMock as unknown as typeof fetch);

// Import AFTER mocks.
import { FirebaseVerificationError, verifyFirebaseIdToken } from '@/lib/server/firebase-verify';

beforeEach(() => {
  fetchMock.mockClear();
  process.env.FIREBASE_PROJECT_ID = 'test-project';
});

describe('verifyFirebaseIdToken — accept', () => {
  it('accepts a fully valid token and returns its claims', async () => {
    const claims = await verifyFirebaseIdToken(await makeToken(baseClaims));
    expect(claims.sub).toBe('test-firebase-uid-123');
    expect(claims.email).toBe('player@example.com');
    expect(claims.aud).toBe('test-project');
  });
});

describe('verifyFirebaseIdToken — reject matrix', () => {
  it('rejects a missing token', async () => {
    await expect(verifyFirebaseIdToken('')).rejects.toMatchObject({ code: 'missing-token' });
  });

  it('rejects a malformed token (not three segments)', async () => {
    await expect(verifyFirebaseIdToken('not-a-token')).rejects.toMatchObject({
      code: 'malformed-token',
    });
  });

  it('rejects a token with a tampered payload (signature mismatch)', async () => {
    const token = await makeToken(baseClaims);
    const [, payload, signature] = token.split('.');
    const forged = Buffer.from(
      JSON.stringify({ ...baseClaims, sub: 'attacker-uid' }),
    ).toString('base64url');
    await expect(verifyFirebaseIdToken(`${token.split('.')[0]}.${forged}.${signature}`)).rejects.toMatchObject(
      { code: 'invalid-signature' },
    );
  });

  it('rejects a token signed by an unknown key', async () => {
    const other = generateKeyPairSync('rsa', { modulusLength: 2048 }).privateKey;
    await expect(verifyFirebaseIdToken(await makeToken(baseClaims, other))).rejects.toMatchObject(
      { code: 'invalid-signature' },
    );
  });

  it('rejects an expired token', async () => {
    const expired: TestClaims = { ...baseClaims, exp: Math.floor(Date.now() / 1000) - 10 };
    await expect(verifyFirebaseIdToken(await makeToken(expired))).rejects.toMatchObject({
      code: 'expired-token',
    });
  });

  it('rejects a wrong-audience token', async () => {
    const wrongAud: TestClaims = { ...baseClaims, aud: 'other-project' };
    await expect(verifyFirebaseIdToken(await makeToken(wrongAud))).rejects.toMatchObject({
      code: 'invalid-audience',
    });
  });

  it('rejects a wrong-issuer token', async () => {
    const wrongIss: TestClaims = { ...baseClaims, iss: 'https://evil.example/test-project' };
    await expect(verifyFirebaseIdToken(await makeToken(wrongIss))).rejects.toMatchObject({
      code: 'invalid-issuer',
    });
  });

  it('rejects a token with an empty subject', async () => {
    const noSub: TestClaims = { ...baseClaims, sub: '' };
    await expect(verifyFirebaseIdToken(await makeToken(noSub))).rejects.toMatchObject({
      code: 'invalid-subject',
    });
  });

  it('rejects tokens with the wrong algorithm header', async () => {
    const header = b64url(JSON.stringify({ alg: 'none', kid: KID }));
    const payload = b64url(JSON.stringify(baseClaims));
    await expect(verifyFirebaseIdToken(`${header}.${payload}.x`)).rejects.toMatchObject({
      code: 'malformed-token',
    });
  });

  it('is a FirebaseVerificationError instance (route maps it, not a 502)', async () => {
    const error = await verifyFirebaseIdToken('').catch((e) => e);
    expect(error).toBeInstanceOf(FirebaseVerificationError);
  });
});
