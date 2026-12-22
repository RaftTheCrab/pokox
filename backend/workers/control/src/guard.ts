// OD-2 D1 — The seam-level guard for every /v1/* route.
//
// One ordered policy table keyed on method + path pattern (D1-a): the single
// choke point in server.ts consults this before the route chain runs. The
// table is the documentation — a route change that does not update it fails
// the contract tests.
//
// Route classes (D1-c, from the verified-caller table in art_slRvECTJ §5):
//   service   — trusted callers holding the ticketSecret-derived token
//               (portal forwards, C++ host): chunks PUT, publish, slots
//               register, presence POST, internal/commit, tickets/store.
//   firebase  — player-facing routes carrying the same Firebase ID token the
//               portal verifies: presence GET, matchmake, tickets/exchange,
//               wallet, and (per the D1-d override) auth/session.
//   public    — the four verified unauthenticated callers stay open:
//               /health (exempt) and catalog/manifest/chunks GET under the
//               generous default tier.
//
// Rate limiting is per-identity where a credential exists (the service token
// or the Firebase subject) and per-connection-IP for public reads — the
// loopback bind makes proxied player traffic share the portal's address
// (art_slRvECTJ §2), which is exactly why identity-carrying routes key on the
// credential, not the socket.

import type { IncomingMessage } from 'node:http';
import { isValidServiceToken, verifyFirebaseAuth } from './auth.ts';
import type { FirebaseTokenClaims } from './firebase-verify.ts';
import { type RateLimitStoreLike, type RateLimitTier } from './rate-limit.ts';
import { SUB_IDENTITY_HEADER, type SubIdentityVerifier } from './sub-identity.ts';

export type AuthRequirement = 'service' | 'firebase' | 'public';

export interface RoutePolicy {
  auth: AuthRequirement;
  tier: RateLimitTier;
}

interface PolicyEntry extends RoutePolicy {
  /** Matches `method + path`; the first matching entry wins. */
  match: (method: string, path: string) => boolean;
}

// Ordered: most specific first. The catch-all public entry must be last.
const POLICY_TABLE: readonly PolicyEntry[] = [
  // -- Exempt: liveness probe ------------------------------------------------
  { auth: 'public', tier: 'default', match: (m, p) => m === 'GET' && p === '/health' },

  // -- Service-protected writes (trusted callers only) ------------------------
  { auth: 'service', tier: 'publish', match: (m, p) => m === 'PUT' && /^\/v1\/chunks\/[0-9a-f]{64}$/.test(p) },
  { auth: 'service', tier: 'publish', match: (m, p) => m === 'POST' && p === '/v1/publish' },
  { auth: 'service', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/slots/register' },
  { auth: 'service', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/presence' },
  { auth: 'service', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/internal/commit' },
  // P4 D3: the portal stores the launch ticket under the handle it minted
  // (service trust covers the portal; the player never sees this route).
  { auth: 'service', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/tickets/store' },
  // OD-4 D4: the operator's removal write — high-impact, so the tight
  // publish tier, service token only.
  {
    auth: 'service',
    tier: 'publish',
    match: (m, p) => m === 'POST' && /^\/v1\/games\/[^/]+\/takedown$/.test(p),
  },
  // OD-4 D4: the ops read path — the review "console" for P5 scale is raw
  // JSON behind the service token. Generous read tier keyed on the service
  // identity.
  {
    auth: 'service',
    tier: 'default',
    match: (m, p) => m === 'GET' && (p === '/v1/moderation/events' || p === '/v1/moderation/cases'),
  },

  // -- Firebase-protected player routes --------------------------------------
  // D1-d override: auth/session verifies a Firebase ID token; the bare-handle
  // mint is gone. Auth tier 10/min.
  { auth: 'firebase', tier: 'auth', match: (m, p) => m === 'POST' && p === '/v1/auth/session' },
  // P6 D5 (wave row 8 / P1-6): presence reads are service-token only. The
  // portal's friend forward (service token, session-authenticated, scoped to
  // the reader's own list) is the only consumer; a direct player token could
  // enumerate arbitrary usernames' presence, and a Firebase uid cannot be
  // matched against presence's username keys to scope the query.
  { auth: 'service', tier: 'economy', match: (m, p) => m === 'GET' && p === '/v1/presence' },
  { auth: 'firebase', tier: 'match', match: (m, p) => m === 'POST' && p === '/v1/matchmake' },
  // P4 D3: the signed-in client exchanges the deep-link handle for the
  // launch ticket — same credential class as matchmake, same match tier.
  { auth: 'firebase', tier: 'match', match: (m, p) => m === 'POST' && p === '/v1/tickets/exchange' },
  { auth: 'firebase', tier: 'economy', match: (m, p) => m === 'GET' && /^\/v1\/wallet\/[^/]+$/.test(p) },

  // OD-4 P5 D2: the Exchange — mutating share-trade routes carry a verified
  // Firebase claim on the economy tier (30/min per user); the book read is
  // public under the default tier. The 18+ / step-up / velocity checks run in
  // the route (ordered), never in the table — the table resolves the auth
  // requirement and rate tier before any route code runs.
  { auth: 'firebase', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/exchange/list' },
  { auth: 'firebase', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/exchange/fill' },
  { auth: 'firebase', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/exchange/cancel' },
  // The freeze overturn is an operator action (service token), not player-facing.
  { auth: 'service', tier: 'economy', match: (m, p) => m === 'POST' && p === '/v1/exchange/unfreeze' },
  { auth: 'public', tier: 'default', match: (m, p) => m === 'GET' && /^\/v1\/exchange\/book\/[^/]+$/.test(p) },

  // -- Public reads under the default tier ------------------------------------
  { auth: 'public', tier: 'default', match: (m, p) => m === 'GET' && p === '/v1/catalog' },
  { auth: 'public', tier: 'default', match: (m, p) => m === 'GET' && /^\/v1\/games\/[^/]+\/manifest$/.test(p) },
  { auth: 'public', tier: 'default', match: (m, p) => m === 'GET' && /^\/v1\/chunks\/[0-9a-f]{64}$/.test(p) },
];

/** The policy for a request, or null for unknown routes (the 404 path). */
export function policyFor(method: string, path: string): RoutePolicy | null {
  for (const entry of POLICY_TABLE) {
    if (entry.match(method, path)) return { auth: entry.auth, tier: entry.tier };
  }
  return null;
}

export type GuardDecision =
  | { kind: 'allowed'; identity: string; claims?: FirebaseTokenClaims }
  | { kind: 'rejected'; status: 401 | 429 | 502; body: Record<string, string>; retryAfterSec?: number };

/**
 * The one seam check: resolves the route's policy, enforces its auth
 * requirement, and records the rate-limit hit — all before the route chain
 * runs. Rejected requests never reach a route handler, so a blocked flood
 * costs no SQLite query and no store call (the PR #28 store-not-called
 * invariant).
 *
 * `identity` for admitted requests: the credential itself (service token or
 * Firebase subject) for protected routes, the connection address for public
 * reads.
 */
export async function enforceRoutePolicy(
  req: IncomingMessage,
  method: string,
  path: string,
  ctx: {
    serviceToken: string;
    // OD-5 D4: the in-memory store or the Valkey-backed one — the guard
    // awaits either, so the seam below never knows which is wired.
    rateLimits: RateLimitStoreLike;
    nowMs: number;
    subIdentities: SubIdentityVerifier;
  },
): Promise<GuardDecision> {
  const policy = policyFor(method, path);
  if (!policy) return { kind: 'allowed', identity: '' }; // unknown route -> the 404 path

  const identityFor = (cred: string): string => `${policy.tier}:${cred}`;

  if (policy.auth === 'service') {
    const presented = req.headers['x-pokox-service-token'];
    const headerValue = Array.isArray(presented) ? presented[0] : presented;
    if (!isValidServiceToken(headerValue, ctx.serviceToken)) {
      return { kind: 'rejected', status: 401, body: { error: 'unauthorized' } };
    }
    const decision = await ctx.rateLimits.hit(policy.tier, identityFor('service'), ctx.nowMs);
    return finishRate(policy, decision, 'service');
  }

  if (policy.auth === 'firebase') {
    // A trusted service caller (the portal forwarding a player request it has
    // already verified and rate-limited) satisfies the credential with the
    // service token — spec D1-b: portal callers present the service token.
    const presentedService = req.headers['x-pokox-service-token'];
    const serviceValue = Array.isArray(presentedService) ? presentedService[0] : presentedService;
    if (isValidServiceToken(serviceValue, ctx.serviceToken)) {
      // OD-5 D3 (T-1): the portal forwards the player identity it already
      // verified, MACed under the shared secret — a valid one keys the
      // player's own bucket instead of the literal 'service' bucket 31
      // concurrent players used to starve each other with. Anything that
      // fails to verify (missing, malformed, stale, replayed, wrong key)
      // falls back to that shared bucket — fails closed, never open.
      const presentedSub = req.headers[SUB_IDENTITY_HEADER];
      const subValue = Array.isArray(presentedSub) ? presentedSub[0] : presentedSub;
      const sub = ctx.subIdentities.verify(subValue, ctx.nowMs);
      const decision = await ctx.rateLimits.hit(policy.tier, identityFor(sub ?? 'service'), ctx.nowMs);
      return finishRate(policy, decision, sub ?? 'service');
    }
    const presented = req.headers.authorization;
    const headerValue = Array.isArray(presented) ? presented[0] : presented;
    const auth = await verifyFirebaseAuth(headerValue);
    if (!auth.ok) {
      return {
        kind: 'rejected',
        status: auth.status,
        body: { error: auth.status === 401 ? 'unauthorized' : auth.error },
      };
    }
    const decision = await ctx.rateLimits.hit(policy.tier, identityFor(auth.claims.sub), ctx.nowMs);
    const finished = finishRate(policy, decision, auth.claims.sub);
    if (finished.kind === 'allowed') finished.claims = auth.claims;
    return finished;
  }

  // Public: keyed on the connection address. Behind the loopback bind this is
  // the portal's address for proxied traffic — the accepted player-blind
  // posture for the generous default tier (art_slRvECTJ §2).
  const peer = req.socket.remoteAddress ?? 'unknown';
  const decision = await ctx.rateLimits.hit(policy.tier, identityFor(peer), ctx.nowMs);
  return finishRate(policy, decision, peer);
}

function finishRate(
  policy: RoutePolicy,
  decision: { allowed: boolean; retryAfterSec: number },
  identity: string,
): GuardDecision {
  if (!decision.allowed) {
    return {
      kind: 'rejected',
      status: 429,
      body: { error: 'rate_limited', tier: policy.tier },
      retryAfterSec: decision.retryAfterSec,
    };
  }
  return { kind: 'allowed', identity };
}
