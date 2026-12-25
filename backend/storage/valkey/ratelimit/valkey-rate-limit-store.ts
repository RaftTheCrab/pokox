// OD-5 D4 (T-2) — the Valkey-backed rate store, closing row 11 (P2-1): a
// restart of the control plane must not hand an attacker a fresh quota.
//
// Sliding window over a sorted set per tier:identity bucket — members are the
// hit timestamps (score and member are the same ms). One pipeline does the
// whole read step (ZREMRANGEBYSCORE prunes expired hits, ZCARD counts the
// window, ZRANGE WITHSCORES head carries the oldest hit for Retry-After);
// admission is a second pipeline (ZADD + EXPIRE) that only runs when the
// count is under the tier limit. Blocked attempts are never recorded as hits
// — the pure core's invariant — so Retry-After is exactly the time until the
// oldest admitted hit leaves the window.
//
// Fail-closed: a store error (connection lost, timeout, garbage reply)
// admits nothing — the decision is deny with the same Retry-After shape a
// tripped tier produces (docs/plan/27 §2.2), never an open door. The warning
// is rate-limited per bucket so a dead Valkey cannot turn log volume into
// the next incident.
//
// Concurrency note: the read and admit steps are separate round trips, so
// two simultaneous hits can both observe count == limit-1 and both ZADD —
// an over-admit bounded by in-flight requests on one bucket. Closing that
// race needs WATCH/Lua, which the D4 design explicitly keeps off the table;
// the row-11 fix (quota survives restarts) does not depend on it.

import { randomBytes } from 'node:crypto';
import { RATE_LIMIT_TIERS, type RateLimitTier, type RateLimitPolicy } from '../../../workers/control/src/rate-limit.ts';

/**
 * The node-redis surface this store touches. Structural: a real
 * `RedisClientType` satisfies it; so does a minimal fake in tests.
 */
export interface ValkeyMulti {
  zRemRangeByScore(key: string, min: number | string, max: number | string): ValkeyMulti;
  zCard(key: string): ValkeyMulti;
  zAdd(key: string, members: { score: number; value: string } | { score: number; value: string }[]): ValkeyMulti;
  zRangeWithScores(key: string, start: number, stop: number): ValkeyMulti;
  expire(key: string, seconds: number): ValkeyMulti;
  exec(): Promise<unknown[]>;
}

// Single atomic Lua sliding-window script: prunes expired hits, checks
// window cardinality, conditionally inserts the unique hit member, and
// refreshes the key TTL — eliminating the ZCARD -> ZADD race across replicas.
const SLIDING_WINDOW_LUA = `
local key = KEYS[1]
local nowMs = tonumber(ARGV[1])
local windowMs = tonumber(ARGV[2])
local limit = tonumber(ARGV[3])
local member = ARGV[4]
local ttlSec = tonumber(ARGV[5])

redis.call('ZREMRANGEBYSCORE', key, '-inf', nowMs - windowMs)
local count = redis.call('ZCARD', key)
if count >= limit then
  local oldest = redis.call('ZRANGE', key, 0, 0, 'WITHSCORES')
  redis.call('EXPIRE', key, ttlSec)
  if #oldest >= 2 then
    return { 0, tostring(oldest[2]) }
  end
  return { 0, tostring(nowMs) }
end

redis.call('ZADD', key, nowMs, member)
redis.call('EXPIRE', key, ttlSec)
return { 1, '0' }
`;

export interface ValkeyCommands {
  multi(): ValkeyMulti;
  /** Atomic script execution (node-redis v4/v5 signature). Optional so minimal fakes still satisfy this interface. */
  eval?(script: string, options: { keys: string[]; arguments: string[] }): Promise<unknown>;
  /** Disconnects the socket; used by the server's close hook. */
  quit(): Promise<unknown>;
}

export interface ValkeyRateLimitOptions {
  /** Connected node-redis client (or anything speaking the same commands). */
  client: ValkeyCommands;
  /** Namespace all buckets under one key prefix. */
  keyPrefix?: string;
  /** Bounded store-error warning; defaults to console.error. */
  onError?: (message: string) => void;
}

export type RateLimitDecision = { allowed: boolean; retryAfterSec: number };

const DENY = (retryAfterSec: number): RateLimitDecision => ({ allowed: false, retryAfterSec });

/** Narrow an exec() reply to a count; null keeps the fail-closed door shut. */
function asCount(reply: unknown): number | null {
  const n = Number(reply);
  return Number.isFinite(n) ? n : null;
}

interface OldestHit {
  score: number;
}

/** Narrow ZRANGE WITHSCORES' reply to the first entry's score. */
function asOldestScore(reply: unknown): OldestHit | null {
  if (Array.isArray(reply) && reply.length > 0) {
    const first = reply[0] as { value?: string; score?: unknown } | string;
    if (typeof first === 'object' && first !== null && first.score !== undefined) {
      const score = Number(first.score);
      if (Number.isFinite(score)) return { score };
    }
  }
  return null;
}

export class ValkeyRateLimitStore {
  private readonly client: ValkeyCommands;
  private readonly keyPrefix: string;
  private readonly onError: (message: string) => void;
  /** Log throttle: one warning per bucket per interval. */
  private readonly lastErrorLoggedAt = new Map<string, number>();
  private static readonly ERROR_LOG_INTERVAL_MS = 60_000;

  constructor(options: ValkeyRateLimitOptions) {
    this.client = options.client;
    this.keyPrefix = options.keyPrefix ?? 'pokox:rl:';
    this.onError = options.onError ?? ((message) => console.error(message));
  }

  /**
   * Records one request for tier+identity and returns its admission decision.
   * Same contract as RateLimitStore.hit, async because the window lives in
   * Valkey.
   */
  async hit(tier: RateLimitTier, identity: string, nowMs: number): Promise<RateLimitDecision> {
    const policy: RateLimitPolicy = RATE_LIMIT_TIERS[tier];
    const key = `${this.keyPrefix}${tier}:${identity}`;
    const windowMs = policy.windowSec * 1000;
    const windowStart = nowMs - windowMs;
    const ttlSec = policy.windowSec + 1;
    const member = `${nowMs}:${randomBytes(8).toString('hex')}`;

    // Atomic Lua path (eliminates ZCARD -> ZADD race under concurrent bursts).
    if (typeof this.client.eval === 'function') {
      try {
        const reply = await this.client.eval(SLIDING_WINDOW_LUA, {
          keys: [key],
          arguments: [String(nowMs), String(windowMs), String(policy.limit), member, String(ttlSec)],
        });
        if (!Array.isArray(reply) || reply.length < 2) {
          return this.failClosed(key, 'unreadable Lua reply');
        }
        const allowed = Number(reply[0]) === 1;
        if (allowed) return { allowed: true, retryAfterSec: 0 };
        const oldestScore = Number(reply[1]);
        if (!Number.isFinite(oldestScore)) {
          return this.failClosed(key, 'tripped tier with unreadable oldest-hit');
        }
        return DENY(Math.max(1, Math.ceil((oldestScore + windowMs - nowMs) / 1000)));
      } catch (err) {
        return this.failClosed(key, err instanceof Error ? err.message : String(err));
      }
    }

    let inWindow: number | null;
    let oldest: OldestHit | null;
    try {
      const replies = await this.client
        .multi()
        .zRemRangeByScore(key, '-inf', windowStart)
        .zCard(key)
        .zRangeWithScores(key, 0, 0)
        .expire(key, ttlSec)
        .exec();
      inWindow = asCount(replies[1]);
      oldest = asOldestScore(replies[2]);
    } catch (err) {
      return this.failClosed(key, err instanceof Error ? err.message : String(err));
    }
    if (inWindow === null) return this.failClosed(key, 'unreadable ZCARD reply');
    if (inWindow >= policy.limit) {
      if (oldest === null) return this.failClosed(key, 'tripped tier with unreadable oldest-hit');
      return DENY(Math.max(1, Math.ceil((oldest.score + windowMs - nowMs) / 1000)));
    }

    try {
      // The member must be unique per hit even at the same ms — the in-memory
      // store counts same-ms hits individually, and a flood can absolutely
      // land several in one millisecond. The suffix is never read back; only
      // scores (time order) matter.
      await this.client
        .multi()
        .zAdd(key, { score: nowMs, value: member })
        .expire(key, ttlSec)
        .exec();
    } catch (err) {
      // The read said allow but the admit failed — deny anyway: the next hit
      // re-reads the window, so nothing is lost except this request.
      return this.failClosed(key, err instanceof Error ? err.message : String(err));
    }
    return { allowed: true, retryAfterSec: 0 };
  }

  /** Test hook: clears the log throttle. The Valkey data is the caller's. */
  resetForTests(): void {
    this.lastErrorLoggedAt.clear();
  }

  /**
   * The D5 posture: a limiter that cannot answer admits nothing. The warning
   * is bounded — once per bucket per interval — so a dead Valkey cannot
   * flood the log.
   */
  private failClosed(key: string, reason: string): RateLimitDecision {
    const now = Date.now();
    const last = this.lastErrorLoggedAt.get(key) ?? 0;
    if (now - last >= ValkeyRateLimitStore.ERROR_LOG_INTERVAL_MS) {
      this.lastErrorLoggedAt.set(key, now);
      this.onError(`rate limit store error (denying for safety): ${reason} [${key}]`);
    }
    return DENY(1);
  }
}
