// OD-5 D3 (T-1) — The MACed per-player sub-identity the portal forwards on
// firebase-tier routes.
//
// The portal's forward presents the service token, which used to key every
// forwarded call into the one `tier:service` bucket — 31 concurrent players
// starved each other (D5 row 6). The fix: the portal carries the player
// identity it already verified, as an HMAC over (player identity, timestamp,
// nonce) keyed by a domain-separated derivative of the shared POKO_TICKET_SECRET
// — no new secret to provision. The guard verifies the MAC and keys the rate
// bucket on the player instead of the literal 'service'.
//
// Fails closed, not open: a missing, malformed, stale, replayed, or wrong-key
// sub-identity falls back to today's shared service bucket — never to a
// free-passing identity. Replay protection is the timestamp window plus a
// seen-nonce set for the window's lifetime.
//
// The envelope is mirrored by the portal in frontend/src/lib/server/sub-identity.ts
// (the same mirror pattern as deriveServiceToken / serviceTokenHeaders).

import { createHmac, randomBytes, timingSafeEqual } from 'node:crypto';

export const SUB_IDENTITY_HEADER = 'x-pokox-sub-identity';

/** Domain separation: the sub-identity key is not the service token. */
const SUB_IDENTITY_DOMAIN = 'pokox-sub-identity v1';
const ENVELOPE_VERSION = 'v1';

/** How far a forwarded timestamp may sit from the guard's clock. */
export const SUB_IDENTITY_WINDOW_MS = 120_000;

/** Derives the sub-identity MAC key from the shared ticket secret. */
export function deriveSubIdentityKey(ticketSecret: string): string {
  return createHmac('sha256', ticketSecret).update(SUB_IDENTITY_DOMAIN).digest('hex');
}

function subIdentityMac(subKeyHex: string, sub: string, tsMs: number, nonce: string): string {
  return createHmac('sha256', Buffer.from(subKeyHex, 'hex'))
    .update(`${sub}\n${tsMs}\n${nonce}`)
    .digest('hex');
}

/**
 * The portal-side mint: `v1.<subB64url>.<timestampMs>.<nonce>.<mac>`. The sub
 * rides inside the MACed message (as its pre-encoded utf-8 value), so a stolen
 * envelope is bound to its player and a tampered sub fails the MAC.
 * `nowMs`/`nonce` are injectable for deterministic tests.
 */
export function buildForwardedSubIdentity(
  sub: string,
  subKeyHex: string,
  nowMs: number,
  nonce: string = randomBytes(16).toString('hex'),
): string {
  const subB64 = Buffer.from(sub, 'utf8').toString('base64url');
  return `${ENVELOPE_VERSION}.${subB64}.${nowMs}.${nonce}.${subIdentityMac(subKeyHex, sub, nowMs, nonce)}`;
}

const ENVELOPE_RE = /^v1\.([A-Za-z0-9_-]+)\.(\d+)\.([0-9a-f]{16,64})\.([0-9a-f]{64})$/;

/**
 * The guard-side verify: parses the envelope, checks the timestamp window and
 * the MAC, and rejects a nonce it has already admitted inside the window.
 * Returns the player identity, or null when anything fails to verify — the
 * caller falls back to the shared service bucket.
 */
export class SubIdentityVerifier {
  private readonly subKeyHex: string;
  private readonly seen = new Map<string, number>(); // nonce -> expiry (tsMs + window)

  constructor(subKeyHex: string) {
    this.subKeyHex = subKeyHex;
  }

  verify(presented: string | undefined, nowMs: number): string | null {
    if (!presented) return null;
    const parts = ENVELOPE_RE.exec(presented);
    if (!parts) return null;
    const [, subB64, tsMs, nonce, mac] = parts;
    const ts = Number(tsMs);
    if (Math.abs(nowMs - ts) > SUB_IDENTITY_WINDOW_MS) return null;
    const sub = Buffer.from(subB64, 'base64url').toString('utf8');
    if (!sub) return null;
    const expected = Buffer.from(subIdentityMac(this.subKeyHex, sub, ts, nonce), 'hex');
    if (!timingSafeEqual(Buffer.from(mac, 'hex'), expected)) return null;
    this.prune(nowMs);
    // A fresh-MAC replay (same nonce) is refused — it falls back to the shared
    // bucket rather than re-opening the player's own bucket a second time.
    if (this.seen.has(nonce)) return null;
    this.seen.set(nonce, ts + SUB_IDENTITY_WINDOW_MS);
    return sub;
  }

  private prune(nowMs: number): void {
    for (const [nonce, expiry] of this.seen) {
      if (expiry <= nowMs) this.seen.delete(nonce);
    }
  }
}
