// OD-2 D1 — Sliding-window rate limiting for the /v1/* routes.
//
// The admission core is ported verbatim from the portal's
// frontend/src/lib/security/rate-limit.ts (PR #28): pure, injectable clock,
// only admitted requests consume quota. The store is per-process in-memory by
// design (spec A3) — the same posture as the portal's per-isolate store; the
// control plane is a single-process SQLite service today. OD-5 D4 (T-2) adds
// the Valkey-backed alternative (backend/storage/valkey/ratelimit/), selected
// at boot by POKOX_VALKEY_URI, which closes the row-11 restart-resets-quota
// finding while leaving the unset case exactly as it was here.
//
// Fail-closed: a limiter that cannot answer admits nothing — it answers 429
// with Retry-After (docs/plan/27 §2.2), never an open door. The clock comes
// from the optional now() on ControlPlaneConfig, matching PresenceTtlStore's
// injected-clock pattern one directory over, so window tests are deterministic.

export type RateLimitTier = 'auth' | 'match' | 'economy' | 'publish' | 'chunk_upload' | 'default';

export type RateLimitDecision = { allowed: boolean; retryAfterSec: number };

export interface RateLimitPolicy {
  /** Maximum admitted requests per window. */
  limit: number;
  /** Window length in seconds. */
  windowSec: number;
}

/**
 * What the guard needs from a rate store. Both the in-memory RateLimitStore
 * (sync) and the Valkey-backed one (OD-5 D4, async — the window lives in
 * Valkey) satisfy this structurally; the guard awaits either.
 */
export interface RateLimitStoreLike {
  hit(tier: RateLimitTier, identity: string, nowMs: number): RateLimitDecision | Promise<RateLimitDecision>;
}

/**
 * Tier policies keyed per plan 27 §2.2 as adapted by PR #28. The portal's
 * `chat` tier has no control-plane surface; `default` covers the public reads
 * (catalog, manifest, chunks GET) generously.
 */
export const RATE_LIMIT_TIERS: Readonly<Record<RateLimitTier, RateLimitPolicy>> = {
  auth: { limit: 10, windowSec: 60 },
  match: { limit: 20, windowSec: 60 },
  economy: { limit: 30, windowSec: 60 },
  publish: { limit: 5, windowSec: 3600 },
  chunk_upload: { limit: 120, windowSec: 60 },
  default: { limit: 120, windowSec: 60 },
};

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

const MAX_RATE_LIMIT_KEYS = 25_000;

/**
 * Per-process counter store for the /v1/* routes. One instance per server;
 * `nowMs` is injectable so tests drive windows deterministically.
 */
export class RateLimitStore {
  private readonly hits = new Map<string, number[]>();
  private readonly maxKeys: number;

  constructor(maxKeys: number = MAX_RATE_LIMIT_KEYS) {
    this.maxKeys = maxKeys;
  }

  private pruneIfNeeded(nowMs: number): void {
    if (this.hits.size < this.maxKeys) return;
    for (const [k, timestamps] of this.hits) {
      const tier = k.slice(0, k.indexOf(':')) as RateLimitTier;
      const windowMs = (RATE_LIMIT_TIERS[tier]?.windowSec ?? 60) * 1000;
      const active = timestamps.filter((t) => t > nowMs - windowMs);
      if (active.length === 0) {
        this.hits.delete(k);
      } else {
        this.hits.set(k, active);
      }
    }
    while (this.hits.size >= this.maxKeys) {
      const oldestKey = this.hits.keys().next().value;
      if (oldestKey === undefined) break;
      this.hits.delete(oldestKey);
    }
  }

  /**
   * Records one request for tier+identity and returns its admission decision.
   * Blocked attempts are never recorded as hits (the pure core's invariant).
   */
  hit(tier: RateLimitTier, identity: string, nowMs: number): { allowed: boolean; retryAfterSec: number } {
    const policy = RATE_LIMIT_TIERS[tier];
    const safeId = identity.length > 128 ? identity.slice(0, 128) : identity;
    const key = `${tier}:${safeId}`;
    const windowMs = policy.windowSec * 1000;
    const prior = (this.hits.get(key) ?? []).filter((t) => t > nowMs - windowMs);
    const decision = decideSlidingWindow(prior, nowMs, policy);
    if (decision.allowed) {
      if (!this.hits.has(key)) this.pruneIfNeeded(nowMs);
      prior.push(nowMs);
      this.hits.set(key, prior);
    } else if (prior.length === 0) {
      this.hits.delete(key);
    }
    return decision;
  }

  /** Test hook: clears every counter so tests start fresh. */
  resetForTests(): void {
    this.hits.clear();
  }
}
