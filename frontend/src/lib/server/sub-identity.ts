// OD-5 D3 (T-1) — Portal-side builder for the MACed per-player sub-identity
// forwarded to the control plane's firebase-tier routes.
//
// Without it, every portal forward keys the guard's single `tier:service`
// rate bucket — 31 concurrent players starve each other (D5 row 6). The
// forward carries the session identity the portal already verified, MACed
// under a domain-separated derivative of the shared POKO_TICKET_SECRET (the
// control-plane verifier is backend/workers/control/src/sub-identity.ts —
// the same mirror pattern as deriveServiceToken / serviceTokenHeaders).
//
// Fails closed: no session (a pure service call) attaches nothing, and a
// missing ticket secret attaches nothing — the guard falls back to the
// shared service bucket for anything it cannot verify.

import { createHmac, randomBytes } from 'node:crypto';
import { serviceTokenHeaders } from '@/lib/games/ticket';

export const SUB_IDENTITY_HEADER = 'x-pokox-sub-identity';

/** Domain separation: the sub-identity key is not the service token. */
const SUB_IDENTITY_DOMAIN = 'pokox-sub-identity v1';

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
 * The mint: `v1.<subB64url>.<timestampMs>.<nonce>.<mac>`. The sub rides
 * inside the MACed message (as its pre-encoded utf-8 value), so a stolen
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
  return `v1.${subB64}.${nowMs}.${nonce}.${subIdentityMac(subKeyHex, sub, nowMs, nonce)}`;
}

/** The session fields the forward keys on — structural, so tests stay light. */
export type ForwardedSession = {
  username: string;
  uid?: string;
} | null | undefined;

/**
 * Headers for a portal forward of a player's firebase-tier call: the service
 * token plus the MACed sub-identity when a player session exists, the bare
 * service token for pure service calls (catalog reads, tickets/store).
 */
export function forwardedPlayerHeaders(
  session: ForwardedSession,
  env: Record<string, string | undefined> = process.env,
  nowMs: number = Date.now(),
  nonce?: string,
): Record<string, string> {
  const headers = serviceTokenHeaders(env);
  const sub = session ? (session.uid ?? session.username) : undefined;
  const secret = env.POKO_TICKET_SECRET?.trim();
  if (!sub || !secret) return headers;
  return {
    ...headers,
    [SUB_IDENTITY_HEADER]: buildForwardedSubIdentity(sub, deriveSubIdentityKey(secret), nowMs, nonce),
  };
}
