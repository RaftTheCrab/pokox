// OD-1 D2 — Sliding-window rate limiting for the public api/* routes.
//
// Tier table per docs/plan/27 §2.2, mapped to the portal routes: auth (sign-in
// POST), match (play ticket), economy (inventory purchase), publish (studio
// keys), chat (lobby chat POST), and a generous default for public reads —
// GET /api/games/[word]/chat being the unauthenticated Postgres-hot endpoint.
//
// The admission core is pure (injected now, prior hits in, decision out); the
// counter store is per-isolate in-memory by design (spec D2): the plans' Valkey
// backend does not exist yet, and a Postgres counter would add a round-trip to
// every request through the per-request Hyperdrive pool. The guard is called
// inline at the top of each mutating route, matching the isSameOriginRequest
// house style; there is no middleware.ts.
//
// Fail-closed: a limiter that cannot answer admits nothing — it answers 429
// with Retry-After (docs/plan/27 §2.2), never an open door.

export type RateLimitTier = 'auth' | 'match' | 'economy' | 'publish' | 'chat' | 'default';

export interface RateLimitPolicy {
  /** Maximum admitted requests per window. */
  limit: number;
  /** Window length in seconds. */
  windowSec: number;
}

/**
 * Tier policies keyed per plan 27 §2.2. auth/publish are per IP (no session
 * exists / keys are pre-auth surfaces); match/economy/chat are per user with
 * IP fallback for signed-out callers (spec Q6: shared-NAT false positives are
 * the accepted safer default). `default` covers public reads.
 */
export const RATE_LIMIT_TIERS: Readonly<Record<RateLimitTier, RateLimitPolicy>> = {
  auth: { limit: 10, windowSec: 60 },
  match: { limit: 20, windowSec: 60 },
  economy: { limit: 30, windowSec: 60 },
  publish: { limit: 5, windowSec: 3600 },
  chat: { limit: 30, windowSec: 60 },
  default: { limit: 120, windowSec: 60 },
};

export interface RateLimitDecision {
  allowed: boolean;
  /** Seconds until the window admits the next request; 0 when allowed. */
  retryAfterSec: number;
  /**
   * True only on the FIRST blocked request for this tier+identity in the
   * current window period — the emit-once signal for moderation hooks, so a
   * flood cannot amplify into one audit row per blocked request. Computed by
   * the store (it owns the last-trip timestamp), not by the pure core.
   */
  justTripped: boolean;
}

/**
 * Pure sliding-window admission: counts prior hits strictly inside the window
 * ending at nowMs and decides the next one. Only admitted requests consume
 * quota — blocked attempts never extend the window, so Retry-After is exactly
 * the time until the oldest admitted hit leaves it.
 */
export function decideSlidingWindow(
  priorHits: readonly number[],
  nowMs: number,
  policy: RateLimitPolicy,
): { allowed: boolean; retryAfterSec: number } {
  const windowMs = policy.windowSec * 1000;
  const inWindow = priorHits.filter((t) => t > nowMs - windowMs);
  if (inWindow.length >= policy.limit) {
    const oldest = Math.min(...inWindow);
    const retryAfterSec = Math.max(1, Math.ceil((oldest + windowMs - nowMs) / 1000));
    return { allowed: false, retryAfterSec };
  }
  return { allowed: true, retryAfterSec: 0 };
}

// -- Per-isolate counter store ----------------------------------------------

const MAX_RATE_LIMIT_KEYS = 25_000;
const hits = new Map<string, number[]>();
const lastTripMs = new Map<string, number>();

function keyFor(tier: RateLimitTier, identity: string): string {
  const safeId = identity.length > 128 ? identity.slice(0, 128) : identity;
  return `${tier}:${safeId}`;
}

function pruneIfNeeded(nowMs: number): void {
  if (hits.size < MAX_RATE_LIMIT_KEYS) return;
  for (const [k, timestamps] of hits) {
    const tier = k.slice(0, k.indexOf(':')) as RateLimitTier;
    const windowMs = (RATE_LIMIT_TIERS[tier]?.windowSec ?? 60) * 1000;
    const active = timestamps.filter((t) => t > nowMs - windowMs);
    if (active.length === 0) {
      hits.delete(k);
    } else {
      hits.set(k, active);
    }
  }
  for (const [k, trippedAt] of lastTripMs) {
    const tier = k.slice(0, k.indexOf(':')) as RateLimitTier;
    const windowMs = (RATE_LIMIT_TIERS[tier]?.windowSec ?? 60) * 1000;
    if (trippedAt <= nowMs - windowMs) {
      lastTripMs.delete(k);
    }
  }
  while (hits.size >= MAX_RATE_LIMIT_KEYS) {
    const oldestKey = hits.keys().next().value;
    if (oldestKey === undefined) break;
    hits.delete(oldestKey);
    lastTripMs.delete(oldestKey);
  }
}

/**
 * Records one request for tier+identity and returns its admission decision.
 * `nowMs` is injectable for tests; production callers use the default clock.
 */
export function hitRateLimit(
  tier: RateLimitTier,
  identity: string,
  nowMs: number = Date.now(),
): RateLimitDecision {
  const policy = RATE_LIMIT_TIERS[tier];
  const key = keyFor(tier, identity);
  const windowMs = policy.windowSec * 1000;
  const prior = (hits.get(key) ?? []).filter((t) => t > nowMs - windowMs);
  const decision = decideSlidingWindow(prior, nowMs, policy);
  if (decision.allowed) {
    if (!hits.has(key)) pruneIfNeeded(nowMs);
    prior.push(nowMs);
    hits.set(key, prior);
    return { ...decision, justTripped: false };
  }
  // Emit-once per window: only the first block after a fresh window trips.
  // The admitted count stays at the limit for the whole blocked period, so it
  // cannot distinguish a trip from the blocks that follow it.
  const last = lastTripMs.get(key) ?? Number.NEGATIVE_INFINITY;
  const justTripped = last <= nowMs - windowMs;
  if (justTripped) {
    if (!lastTripMs.has(key) && lastTripMs.size >= MAX_RATE_LIMIT_KEYS) {
      const oldestTripKey = lastTripMs.keys().next().value;
      if (oldestTripKey !== undefined) lastTripMs.delete(oldestTripKey);
    }
    lastTripMs.set(key, nowMs);
  }
  return { ...decision, justTripped };
}

/** Test hook: clears every counter and trip marker so tests start fresh. */
export function resetRateLimitsForTests(): void {
  hits.clear();
  lastTripMs.clear();
}

// -- Thin route guards (isSameOriginRequest house style) ---------------------

/** Best-effort client IP: Cloudflare's connecting-IP, then the rightmost XFF hop. */
export function clientIpFrom(req: Request): string {
  // P6 D5 (wave row 9 / P1-5): cf-connecting-ip is set — and overwritten —
  // by the Cloudflare edge the portal always runs behind, so a client cannot
  // spoof it through the edge; it is the one header trusted outright.
  // x-forwarded-for's FIRST entry is client-supplied on every hop, and
  // rotating it was a free rate-bucket reset (P1-5's attack). The LAST entry
  // is the one the nearest trusted proxy appended, so it is the only XFF
  // entry trusted. Residual, accepted: a caller that reaches the origin
  // directly — off the edge (local dev, a misdirected origin hit) — controls
  // the whole XFF chain and can still rotate buckets; the edge topology is
  // the lock, documented in the P6 D5 wave report.
  const cf = req.headers.get('cf-connecting-ip');
  if (cf) return cf.trim();
  const forwarded = req.headers.get('x-forwarded-for');
  if (forwarded) {
    const entries = forwarded.split(',').map((e) => e.trim()).filter(Boolean);
    const last = entries[entries.length - 1];
    if (last) return last;
  }
  return 'unknown-ip';
}

/** The pinned 429 contract: this exact body shape plus Retry-After. */
export function rateLimitedResponse(retryAfterSec: number): Response {
  return new Response(JSON.stringify({ error: 'Too many requests. Slow down and retry shortly.' }), {
    status: 429,
    headers: {
      'content-type': 'application/json',
      'retry-after': String(Math.max(1, Math.ceil(retryAfterSec))),
    },
  });
}

/**
 * First-line guard for routes without a post-limit hook: records the hit and
 * returns the 429 response when the tier is exhausted, else null. A limiter
 * that throws is treated as a tripped window — fail-closed per plan 27 §2.2.
 */
export function enforceRateLimit(
  req: Request,
  tier: RateLimitTier,
  identity: string,
): Response | null {
  let decision: RateLimitDecision;
  try {
    decision = hitRateLimit(tier, identity);
  } catch {
    return rateLimitedResponse(RATE_LIMIT_TIERS[tier].windowSec);
  }
  return decision.allowed ? null : rateLimitedResponse(decision.retryAfterSec);
}
