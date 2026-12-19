// OD-2 D1 — Credentials for the /v1/* guard: a shared service token for the
// trusted callers (portal forwards, C++ host) and Firebase ID tokens for
// player-facing requests.
//
// Service token: an HMAC-SHA256 over a fixed domain string, derived from the
// already-shared ticketSecret — the portal and the host both hold it (the
// launch-ticket signer and the SIGNIN secret are the same value). One secret,
// two jobs is an accepted trade while the control plane is loopback-only
// (spec A2); a dedicated secret is the follow-up if that ever changes.
// Comparison is timingSafeEqual over the raw header value — no prefix
// parsing, no length leak.
//
// Firebase tokens: the vendored verifier beside this file (firebase-verify.ts)
// does the full check — signature, expiry, aud, iss, sub. Fail-closed: a
// missing FIREBASE_PROJECT_ID or an unreachable Google is a thrown plain
// Error, which the guard maps to 502 — never to a trusted identity.

import { createHmac, timingSafeEqual } from 'node:crypto';
import {
  FirebaseVerificationError,
  verifyFirebaseIdToken,
  type FirebaseTokenClaims,
} from './firebase-verify.ts';

export const SERVICE_TOKEN_HEADER = 'x-pokox-service-token';
export const FIREBASE_TOKEN_HEADER = 'authorization';

const SERVICE_TOKEN_DOMAIN = 'pokox-control-plane v1';

/** Derives the control-plane service token from the shared ticket secret. */
export function deriveServiceToken(ticketSecret: string): string {
  return createHmac('sha256', ticketSecret).update(SERVICE_TOKEN_DOMAIN).digest('hex');
}

/** Constant-time comparison of the presented header value against the expected token. */
export function isValidServiceToken(presented: string | undefined, expectedToken: string): boolean {
  if (!presented) return false;
  const a = Buffer.from(presented);
  const b = Buffer.from(expectedToken);
  if (a.length !== b.length) return false;
  return timingSafeEqual(a, b);
}

export type FirebaseAuthResult =
  | { ok: true; claims: FirebaseTokenClaims }
  | { ok: false; status: 401 | 502; error: string };

/**
 * Verifies a Bearer Firebase ID token. Rejections map to 401; verification
 * being UNAVAILABLE (env unset, Google unreachable) maps to 502 — the portal's
 * errorFor split, so a broken verifier never becomes an open door.
 */
export async function verifyFirebaseAuth(headerValue: string | undefined): Promise<FirebaseAuthResult> {
  const token = headerValue?.startsWith('Bearer ') ? headerValue.slice('Bearer '.length).trim() : '';
  try {
    const claims = await verifyFirebaseIdToken(token);
    return { ok: true, claims };
  } catch (err) {
    if (err instanceof FirebaseVerificationError) {
      return { ok: false, status: 401, error: 'unauthorized' };
    }
    return { ok: false, status: 502, error: 'verification_unavailable' };
  }
}
