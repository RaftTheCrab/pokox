// OD-2 D1 — Firebase test-token issuer for the control-plane Node tests.
//
// Same pattern as the portal's firebase-verify.test.ts and the same embedded
// test keypair as server/identity/tests/support/test_tokens.hpp (flavor 2):
// tokens are real RS256 JWSs signed by a keypair whose private half is
// published in the repo deliberately — it can never sign anything real.
// Google's cert-metadata fetch is stubbed to return the matching public key,
// so the vendored verifier runs its full signature path offline.
//
// The real fetch is kept for every other URL — the contract tests talk HTTP
// to a live server on loopback and must not lose it.
import { constants, createPrivateKey, generateKeyPairSync, sign as cryptoSign, createPublicKey, type KeyObject } from 'node:crypto';
import { resetSigningKeysForTests } from '../../src/firebase-verify.ts';

export const TEST_PROJECT_ID = 'test-project';
export const TEST_KID = 'test-key-1';

// The same published test keypair as test_tokens.hpp (test-only material).
const TEST_PRIVATE_KEY_PEM = `-----BEGIN PRIVATE KEY-----
MIIEvQIBADANBgkqhkiG9w0BAQEFAASCBKcwggSjAgEAAoIBAQDLyS8V55wC822w
aePCW/bkn1GBb3miHPOpdW8XkHRlMIE62sZwQ7Gg/iLtGmZYW7eEmROwDXrPgrnF
GESiOQvHbJXPaJqmg94JQj+IV3LrX8aPdjB1ml8X9qifeZ7IpCcakgBYw5BLGAMt
a7BKOrIPZz6F70gG1ljgtKkgRIvfS92SLswrDfd0Yy2FmbPYjl6KtkMsC5mnuI/V
8gQ4LskjKNwkocqa+CVhNRHsy6LBupergjXKrDX1hC3PJ2b/ZrM1g/M7dPHkGcZL
9cEtj/70RXxrwYhlxLd1fnQD4KJwHuxTciQBleqGnE6e7lZV0nsWrX2lj+mzEfm/
MbBf74KpAgMBAAECggEAWvtV0c5HeYvMF5yXCqG7b2Pv5D1sTSPm52veLuOYC8tl
juy49stKRUnhNwF32xALtaAQSaQjBf1jyiqlDdYxO5ZvphuaHCi4m2Kf8dO1I3/t
qwRF62OB/DVsIFMQwJyFNtgjXn3lcJlmZcN0ABgHglgCcpKbki3lnWEbNyRTXFv6
470df4xoKZVRgQovtg/UH6uAAPrt+SO0siWAuHnWWNYN7XY98Y5cDtpuJTQ+NAV/
EUFkwCKZSjLjlfape74mtBh6P4b2K5+kw5Yfsjk/r/4PsyHYvfyqyRcTIBNqvhz9
XoJppXVGVyR5+t1TpYC+Jc/yug+zim6EQNi8krZFTwKBgQDyDoaaGwPB194DCSuX
mgHAz+4/+halQdoFDmg4FQqx1Zi/iINgJ2np1mMa1zzrVmSnDg+H6YlxbgNzFioU
mRdqtAaIy1HNjVNRW6NgJ0zCNxe6UPUVsbM/zg+rvDUPTvc2sp9XkF1cfVEkQgD0
PnW4X7OGKQtsNRXVMRQPWAcUYwKBgQDXhkycOIYRJPlvQJwJnWrj7foKGBlRMT2g
Yxp2uzCqUftxAWG1HYIMVoRZpfGWtS2R43pIRO1d9W6Knsq/PeDGldtPaVL4/WX/
LhNG0Brgpomq+oWmXXSTuDKW9XhgHLMe88XlesED1UoWl0qITifg6HhpRVl4Eh5m
J3gWtHncgwKBgQDYo3WGsUzwjaIu92MjgPu2tKKYcd0YtNJLGjTelL6IoRHfwm9K
fJwHZBA48pCcVCsrdKMj0jln4r2FoD2zR700i8EZZ1dkb+s08p5LLYE+hY5f+5sO
eodiQKu32W9nrxYEx2NjPFrCr4oSuFwgPVKg3E5RcaS+iNhsgUth3Dgh3wKBgHlq
Nw5q6VwPMFX0V/Mys1zkW9AD839B9i28ptPscGYC+VuYI6scjH7W3oiCa68zMhDV
zbWY3v/nm/aLrjw+Z7p4Aayi8RND7YnsMv/ZjMqyByxDJberPllZk2ZnswCyKlZt
jjbRCJtYNPy1Dk/rd5vEWtEzOEvkKSvzYDuqQFxxAoGAfKu5bA0eaPFkObQm1K+c
cIlu0ZeJfmFiTry1tduz0ZLLx415aCIkcdJyTS6ctlk3+ulOOPOCWuvrQgmBimjr
EJ9F8mrbJlrr90NEJ5fHCxiOioGVrO3QXKNQyfu9YAc7ESG4cit7K2UqvoCAG8Wr
yBzxhNbmDBWOpkfuEV482CQ=
-----END PRIVATE KEY-----`;

let cachedPrivateKey: KeyObject | undefined;

function privateKey(): KeyObject {
  if (!cachedPrivateKey) {
    cachedPrivateKey = createPrivateKey(TEST_PRIVATE_KEY_PEM);
  }
  return cachedPrivateKey;
}

/** The matching SPKI PEM — the value the stubbed metadata endpoint serves. */
export function testPublicKeyPem(): string {
  return createPublicKey(privateKey()).export({ type: 'spki', format: 'pem' }).toString();
}

function b64url(input: Buffer | string): string {
  return Buffer.from(input).toString('base64url');
}

export interface TestClaims {
  iss?: string;
  aud?: string;
  sub: string;
  exp?: number;
  iat?: number;
  email?: string;
}

/** Signs one Firebase-shape ID token with the embedded test key. */
export function makeFirebaseToken(claims: TestClaims, signWith: KeyObject = privateKey()): string {
  const nowSec = Math.floor(Date.now() / 1000);
  const full = {
    iss: claims.iss ?? `https://securetoken.google.com/${TEST_PROJECT_ID}`,
    aud: claims.aud ?? TEST_PROJECT_ID,
    sub: claims.sub,
    exp: claims.exp ?? nowSec + 3600,
    iat: claims.iat ?? nowSec - 60,
    email: claims.email ?? `${claims.sub}@users.pokox.test`,
  };
  const header = b64url(JSON.stringify({ alg: 'RS256', kid: TEST_KID, typ: 'JWT' }));
  const payload = b64url(JSON.stringify(full));
  const signature = cryptoSign('sha256', Buffer.from(`${header}.${payload}`), {
    key: signWith,
    padding: constants.RSA_PKCS1_PADDING,
  });
  return `${header}.${payload}.${b64url(signature)}`;
}

/** A token signed by a different key: structure intact, signature unverifiable. */
export function makeForeignSignedToken(claims: TestClaims): string {
  const other = generateKeyPairSync('rsa', { modulusLength: 2048 }).privateKey;
  return makeFirebaseToken(claims, other);
}

const CERTS_URL = 'https://www.googleapis.com/robot/v1/metadata/x509/securetoken@system.gserviceaccount.com';

/**
 * Stubs Google's cert-metadata endpoint for the vendored verifier and leaves
 * every other URL on the real fetch. Idempotent; returns a restore function.
 */
export function stubGoogleCerts(): () => void {
  const realFetch = globalThis.fetch;
  const stubbed = async (input: RequestInfo | URL, init?: RequestInit): Promise<Response> => {
    const url = typeof input === 'string' ? input : input instanceof URL ? input.toString() : input.url;
    if (url === CERTS_URL) {
      return new Response(JSON.stringify({ [TEST_KID]: testPublicKeyPem() }), { status: 200 });
    }
    return realFetch(input, init);
  };
  globalThis.fetch = stubbed as typeof fetch;
  process.env.FIREBASE_PROJECT_ID = TEST_PROJECT_ID;
  resetSigningKeysForTests();
  return () => {
    globalThis.fetch = realFetch;
    resetSigningKeysForTests();
  };
}
