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
  json: async (): Promise<Record<string, string>> => ({ [KID]: spkiPem(publicKey) }),
}));
vi.stubGlobal('fetch', fetchMock as unknown as typeof fetch);

// Import AFTER mocks.
import {
  FirebaseVerificationError,
  resetSigningKeysForTests,
  verifyFirebaseIdToken,
} from '@/lib/server/firebase-verify';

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

// -- X.509 certificate path (regression: OD-8 staging 502) -------------------
// Google serves PEM CERTIFICATES, not bare SPKI. The first deploy failed with
// 502 because the DER walk mis-extracted SPKI from a real certificate. This
// test embeds a real self-signed cert (thrown away after generation) and its
// matching private key, so importPem's cert branch is exercised end to end.

const CERT_B64 = 'MIIDBzCCAe+gAwIBAgIUMK2YJ8i24K25zqy43m50RJ8zgKYwDQYJKoZIhvcNAQELBQAwEzERMA8GA1UEAwwIb2Q4LXRlc3QwHhcNMjYxMjE4MDkxOTE0WhcNMzYxMjE1MDkxOTE0WjATMREwDwYDVQQDDAhvZDgtdGVzdDCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALsPtZh7pql2vfujmo6AkBC1I7ZLu2+i1XrCIogkFwg2k02SmOZwVZ/82IoTDROa+Nj7OZvPfM94og6Dw5LJWmD29COcRoD6J9B7E4sGIuylzxu3Nu8xufHp+EFJoQewA6ZGH2b92Ola5gHzZQj2gjpLf1p9ZeEQPwt5VcpP7VyS7JmEfFGShWI5VNg1b8C3bsnqJ4+C5LlwR2iUo9L30tbBWdrCT22OSFLG5L0ISUbPDxtgMvgq6kPtsPZhgSKwIa0vbWPJYzqxHF9gtvRhJ4EGbIRM1Lc9RXd1e5m3OCC0pxAqsLIaN08Lozi7qjDFWU2PfJ36+6hrtrbzZCTvyB0CAwEAAaNTMFEwHQYDVR0OBBYEFALR+UCqo5gkcR2wlNZ20uiphk+bMB8GA1UdIwQYMBaAFALR+UCqo5gkcR2wlNZ20uiphk+bMA8GA1UdEwEB/wQFMAMBAf8wDQYJKoZIhvcNAQELBQADggEBAKQpZ5BmboTgMPeaIEzd2Qiy4O+zwCm2/LvPm0z25b+s+iQz5JEvt4JpllSFFr6A8IkX5cxeylaFc9K99baylQwZYiewahoeDUseUTCUVK1tyGRR1UAZXJDdpNBpPafLWbLepLQ4uyel0Qflcy3rdcQmy5YRlxQHYCjE4kWdlmBs96LJoXWZkuFPOFRrJRPEtWoQt0TgupjytXI3wFnfiATr6H7QNsyMzTfMNcdfvq0HHk2ptLPEMuN64mTDiT4tlhrNbM/T+jX1hE3N0nzrj6SpZ50BYdquoz71Ynpt7N4qaNvd8uyCS5b/doHPHn6HSwWL40kG4cJeMno+CZrVsew=';
const CERT_KEY_PEM = `-----BEGIN PRIVATE KEY-----
MIIEvgIBADANBgkqhkiG9w0BAQEFAASCBKgwggSkAgEAAoIBAQC7D7WYe6apdr37
o5qOgJAQtSO2S7tvotV6wiKIJBcINpNNkpjmcFWf/NiKEw0TmvjY+zmbz3zPeKIO
g8OSyVpg9vQjnEaA+ifQexOLBiLspc8btzbvMbnx6fhBSaEHsAOmRh9m/djpWuYB
82UI9oI6S39afWXhED8LeVXKT+1ckuyZhHxRkoViOVTYNW/At27J6iePguS5cEdo
lKPS99LWwVnawk9tjkhSxuS9CElGzw8bYDL4KupD7bD2YYEisCGtL21jyWM6sRxf
YLb0YSeBBmyETNS3PUV3dXuZtzggtKcQKrCyGjdPC6M4u6owxVlNj3yd+vuoa7a2
82Qk78gdAgMBAAECggEAHiRYomawUwe5csIozjQMosiRZdc7r3ApXpPILTBFjtL+
duY7oYwx2+sJ+Gu79HAJD6uhm4f6SFMbp+OXAMDVwaChc9iDataEUl12p3T4bTIF
lqV14mKcoAzPrjN/UWYNHH6ZokaerHFzdRaDbgeMsfiG362rnDG6Ou7VAlnROVSD
4MH0Mat/OWwLRFzCkNUk9hACY8IMaozfgbElEG8QMqPuPnPlgndz/0ENmTnB1f4q
qsl8uZXnI9jnEUCc/VLD+mUs7xYSJMbPNkktomNrGl3dhKqv5RzD9w2EDQUx1Ce9
6wpVn1l2meU95MVXMbp1DAGGhrFxVOqm47xqDfPBKQKBgQDh4gjEDh16t3rUEQZn
f2GVXRsYdOpPY+oiGUSwBXa9dSfygwzusAD2kFXyz1h8pghG2+iAc3+GVpHdulJE
eqSIkp5ZhRLyb0zh3H7msNgYzNaCaT6elmT/nF4sZhqgcEBmScq7ctQGqPJhyhb4
mWGg0kkPj4ZMa32EYzyJy4R2yQKBgQDUAJg/X1lPwhnJhikNZGoNyExcN3/3svUL
ddpqZFiXIwo/CYyj76SFC1EpVqz0mlP+QPqb7dubpBlKFSQSsHN3kspaZr7lO1dt
2/es8RsShvPgUsU615aOseLtIV0ecPT5uKRKtRTY0WX+Al4T+za7s1a0INaDDGxD
1RRgg1NstQKBgQCwMVAFHb2A632zzVPhh0rm5ykreocKRjVrQ6qAYsKsJaZzVCXS
SRd3PD7Ol02+bQQnwYEqMO1YLE67VYq2P7P3k+ZQjaypzod55jRWXbsyHRV1xAJE
UauWdrI+j6ZVXzncj9LDRF5+k2n9PVWNtJaii2TR7nIjSfUuPvoJweYhgQKBgAzO
iGPzp5qI2DPzVdGISlvQyMQdWi6lceYiVXJt42gl5r2OHx/cHy0mVN3RbZtNI1vN
oxX+VXDeheSSyF4UqLUFehHh+RAx+IMbcafR3NfOrTbU6TM3yNGP72xxwoVPP41C
WTJmI/9BDw88J2C/oTvPhqJVBYBfJL8oRRXbeROtAoGBAKIRYpzZAPAy+QLQz2l/
vmliR1vsR9zyn2PEYC0dFSskuYj5duFJiSPJyuD1uzh142LGgORr544WD9TSD3XG
EI6PAot4mQE7j86l0+4QWwNs25c+KAEPF1+HN3HNM9DMBq34cmwttqB0YlqUiIAb
ScfFLf+zVCj4qPwv89LpA1+G
-----END PRIVATE KEY-----`;
const CERT_KID = 'cert-kid-1';

function certPem(): string {
  const lines = CERT_B64.match(/.{1,64}/g) ?? [];
  return ['-----BEGIN CERTIFICATE-----', ...lines, '-----END CERTIFICATE-----'].join('\n');
}

describe('verifyFirebaseIdToken — X.509 certificate keys', () => {
  it('imports a real certificate, extracts SPKI, and verifies a token signed by its key', async () => {
    const certKey = require('node:crypto').createPrivateKey(CERT_KEY_PEM);
    fetchMock.mockImplementationOnce(async () => ({
      ok: true,
      status: 200,
      json: async () => ({ [CERT_KID]: certPem() }),
    }));
    // signingKeys cache was populated by earlier tests; clear it so this test
    // exercises the X.509 cert import path without waiting on refetch cooldown.
    resetSigningKeysForTests();
    const claims = await verifyFirebaseIdToken(
      await (async () => {
        const header = b64url(JSON.stringify({ alg: 'RS256', kid: CERT_KID, typ: 'JWT' }));
        const payload = b64url(JSON.stringify(baseClaims));
        const signature = b64url(
          require('node:crypto').sign('sha256', Buffer.from(`${header}.${payload}`), {
            key: certKey,
            padding: require('node:crypto').constants.RSA_PKCS1_PADDING,
          }),
        );
        return `${header}.${payload}.${signature}`;
      })(),
    );
    expect(claims.sub).toBe('test-firebase-uid-123');
  });
});

