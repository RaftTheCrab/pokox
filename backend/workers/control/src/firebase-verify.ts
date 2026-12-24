// OD-2 D1 — Firebase ID-token verification for the control plane.
//
// Vendored from frontend/src/lib/server/firebase-verify.ts (OD-8 D2 / PR #28)
// with one mechanical change: the portal copy's FirebaseVerificationError used
// a constructor parameter property, which is not erasable syntax — node --test
// runs these files through type stripping (the presence-store.ts house rule),
// so the code is restated as a plain field assignment. Everything else is
// byte-identical in behavior.
//
// Verifies EVERYTHING before an identity is trusted: the RS256 signature
// against Google's rotating public certificates, expiry, audience (aud ===
// FIREBASE_PROJECT_ID), issuer (https://securetoken.google.com/<project>),
// and a non-empty subject. No silent fallback to unverified identity: every
// failure is a typed error the route maps to an honest HTTP status.
//
// Zero dependencies: verification is WebCrypto (crypto.subtle) over Google's
// PUBLIC keys, so no Firebase Admin SDK, no private key, and no
// service-account value is needed here. Config is env-driven
// (FIREBASE_PROJECT_ID).
//
// Google's metadata endpoint returns PEM X.509 CERTIFICATES (kid -> cert).
// crypto.subtle imports SubjectPublicKeyInfo, so the parser below extracts
// the SPKI from each certificate with a minimal DER walk. Bare
// "PUBLIC KEY" PEMs (SPKI directly) are also accepted — that is what the
// unit tests sign with, and it keeps one import path.

export type FirebaseVerifyErrorCode =
  | 'missing-token'
  | 'malformed-token'
  | 'invalid-signature'
  | 'expired-token'
  | 'invalid-audience'
  | 'invalid-issuer'
  | 'invalid-subject';

export class FirebaseVerificationError extends Error {
  // Erasable-syntax-only: a plain field assigned in the constructor, not a
  // parameter property (node --test type-strips this file).
  readonly code: FirebaseVerifyErrorCode;

  constructor(code: FirebaseVerifyErrorCode) {
    super(`Firebase token rejected: ${code}`);
    this.name = 'FirebaseVerificationError';
    this.code = code;
  }
}

export interface FirebaseTokenClaims {
  iss: string;
  aud: string;
  sub: string;
  exp: number;
  iat: number;
  email?: string;
  firebase?: { sign_in_provider?: string };
}

// Correct endpoint per Firebase docs (verified live: the /robots/ variant
// 404s with an HTML page — a wrong character produced honest 502s in the
// first staging deploy, diagnostic-confirmed 2026-12-18).
const CERTS_URL =
  'https://www.googleapis.com/robot/v1/metadata/x509/securetoken@system.gserviceaccount.com';

// Per-process cache with Google's suggested one-hour max-age. On a key
// rotation an unknown kid forces one refetch, throttled by a cooldown so
// bogus kids cannot amplify into outbound Google fetches.
let signingKeys: { keys: Record<string, CryptoKey>; expiresAt: number; fetchedAt: number } | null = null;
const UNKNOWN_KID_REFETCH_COOLDOWN_MS = 30_000;
const CERTS_FETCH_TIMEOUT_MS = 4_000;

/** Test hook: drops the cached signing keys so the next verify refetches. */
export function resetSigningKeysForTests(): void {
  signingKeys = null;
}

function b64urlToBytes(input: string): Uint8Array {
  const padded = input.replace(/-/g, '+').replace(/_/g, '/');
  const binary = atob(padded + '='.repeat((4 - (padded.length % 4)) % 4));
  const bytes = new Uint8Array(binary.length);
  for (let i = 0; i < binary.length; i += 1) bytes[i] = binary.charCodeAt(i);
  return bytes;
}

function b64urlToJson<T>(input: string): T {
  return JSON.parse(new TextDecoder().decode(b64urlToBytes(input))) as T;
}

/** crypto.subtle wants a real ArrayBuffer (BufferSource), not a view. */
function asArrayBuffer(bytes: Uint8Array): ArrayBuffer {
  return bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength) as ArrayBuffer;
}

// -- Minimal DER walking (certificates only, depth-bounded) ------------------

interface DerNode {
  start: number; // content start
  end: number; // content end (exclusive)
}

function readDerLength(bytes: Uint8Array, offset: number): { length: number; headerEnd: number } {
  const first = bytes[offset];
  if (first < 0x80) return { length: first, headerEnd: offset + 1 };
  const count = first & 0x7f;
  if (count === 0 || count > 4) throw new FirebaseVerificationError('malformed-token');
  let length = 0;
  for (let i = 0; i < count; i += 1) length = length * 256 + bytes[offset + 1 + i];
  return { length, headerEnd: offset + 1 + count };
}

function readDerTlv(bytes: Uint8Array, offset: number): DerNode {
  // Skip the identifier octet(s): high-tag numbers are not present in the
  // structures this module walks (sequence/context tags at depth <= 2).
  let cursor = offset + 1;
  const { length, headerEnd } = readDerLength(bytes, cursor);
  cursor = headerEnd;
  return { start: cursor, end: cursor + length };
}

/**
 * Extracts the SubjectPublicKeyInfo block from an X.509 certificate:
 * Certificate ::= SEQUENCE { tbsCertificate, signatureAlgorithm, signatureValue }
 * tbsCertificate ::= SEQUENCE { [version], serial, signature, issuer,
 *                               validity, subject, subjectPublicKeyInfo, ... }
 */
function extractSpkiFromCert(cert: Uint8Array): Uint8Array {
  const outer = readDerTlv(cert, 0);
  const tbs = readDerTlv(cert, outer.start);
  // Walk tbs children: an optional [0] version tag may come first.
  let cursor = tbs.start;
  let first = readDerTlv(cert, cursor);
  if (cert[cursor] === 0xa0) {
    cursor = first.end;
    first = readDerTlv(cert, cursor);
  }
  // `first` is serialNumber. FIVE children follow it before
  // subjectPublicKeyInfo: signature, issuer, validity, subject, SPKI.
  // (Verified byte-identical against `openssl x509 -pubkey` ground truth.)
  let node = first;
  for (let i = 0; i < 5; i += 1) {
    cursor = node.end;
    node = readDerTlv(cert, cursor);
  }
  return cert.slice(cursor, node.end);
}

async function importPem(pem: string): Promise<CryptoKey> {
  const body = pem
    .replace(/-----BEGIN [A-Z ]+-----/, '')
    .replace(/-----END [A-Z ]+-----/, '')
    .replace(/\s+/g, '');
  const der = Uint8Array.from(atob(body), (c) => c.charCodeAt(0));
  const isCert = pem.includes('BEGIN CERTIFICATE');
  const spki = isCert ? extractSpkiFromCert(der) : der;
  return crypto.subtle.importKey('spki', asArrayBuffer(spki), { name: 'RSASSA-PKCS1-v1_5', hash: 'SHA-256' }, false, [
    'verify',
  ]);
}

async function getSigningKeys(forceRefetch = false): Promise<Record<string, CryptoKey>> {
  const now = Date.now();
  if (!forceRefetch && signingKeys && signingKeys.expiresAt > now) return signingKeys.keys;
  if (forceRefetch && signingKeys && now - signingKeys.fetchedAt < UNKNOWN_KID_REFETCH_COOLDOWN_MS) {
    return signingKeys.keys;
  }
  const response = await fetch(CERTS_URL, { signal: AbortSignal.timeout(CERTS_FETCH_TIMEOUT_MS) });
  if (!response.ok) {
    throw new Error(`Google certificate metadata unavailable (HTTP ${response.status})`);
  }
  const map = (await response.json()) as Record<string, string>;
  const keys: Record<string, CryptoKey> = {};
  for (const [kid, pem] of Object.entries(map)) {
    keys[kid] = await importPem(pem);
  }
  signingKeys = { keys, expiresAt: now + 60 * 60 * 1000, fetchedAt: now };
  return keys;
}

/**
 * Verifies a Firebase ID token completely and returns its claims.
 * Throws FirebaseVerificationError with a precise code on any rejection;
 * non-rejection failures (env missing, Google unreachable) surface as plain
 * Errors, which the route maps to 502 — never to a trusted identity.
 */
export async function verifyFirebaseIdToken(token: string): Promise<FirebaseTokenClaims> {
  const projectId = process.env.FIREBASE_PROJECT_ID;
  if (!projectId || projectId.length === 0) {
    throw new Error('FIREBASE_PROJECT_ID is not set (Firebase verification unavailable)');
  }
  if (typeof token !== 'string' || token.length === 0) {
    throw new FirebaseVerificationError('missing-token');
  }
  const parts = token.split('.');
  if (parts.length !== 3) throw new FirebaseVerificationError('malformed-token');

  let header: { alg?: string; kid?: string };
  let claims: FirebaseTokenClaims;
  try {
    header = b64urlToJson(parts[0]);
  } catch {
    throw new FirebaseVerificationError('malformed-token');
  }
  if (header.alg !== 'RS256' || typeof header.kid !== 'string' || header.kid.length === 0) {
    throw new FirebaseVerificationError('malformed-token');
  }
  try {
    claims = b64urlToJson(parts[1]);
  } catch {
    throw new FirebaseVerificationError('malformed-token');
  }

  let keys = await getSigningKeys();
  let key = keys[header.kid];
  if (!key) {
    // Unknown kid: Google may have rotated keys; allow one cooldown-gated refetch.
    keys = await getSigningKeys(true);
    key = keys[header.kid];
  }
  if (!key) throw new FirebaseVerificationError('invalid-signature');

  let sigBytes: Uint8Array;
  try {
    sigBytes = b64urlToBytes(parts[2]);
  } catch {
    throw new FirebaseVerificationError('malformed-token');
  }

  const valid = await crypto.subtle.verify(
    'RSASSA-PKCS1-v1_5',
    key,
    asArrayBuffer(sigBytes),
    asArrayBuffer(new TextEncoder().encode(`${parts[0]}.${parts[1]}`)),
  );
  if (!valid) throw new FirebaseVerificationError('invalid-signature');

  const now = Math.floor(Date.now() / 1000);
  if (typeof claims.exp !== 'number' || claims.exp <= now) {
    throw new FirebaseVerificationError('expired-token');
  }
  if (claims.aud !== projectId) throw new FirebaseVerificationError('invalid-audience');
  if (claims.iss !== `https://securetoken.google.com/${projectId}`) {
    throw new FirebaseVerificationError('invalid-issuer');
  }
  if (typeof claims.sub !== 'string' || claims.sub.length === 0 || claims.sub.length > 128) {
    throw new FirebaseVerificationError('invalid-subject');
  }
  return claims;
}
