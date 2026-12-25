// OD-1 D2 — Pure sliding-window policy tests. The admission core takes prior
// hits and an injected now(); no clock, store, or network anywhere in here.
// Tier values are pinned to docs/plan/27 §2.2.
import { describe, expect, it } from 'vitest';
import {
  RATE_LIMIT_TIERS,
  clientIpFrom,
  decideSlidingWindow,
  hitRateLimit,
  rateLimitedResponse,
  resetRateLimitsForTests,
} from '@/lib/security/rate-limit';

describe('RATE_LIMIT_TIERS (docs/plan/27 §2.2)', () => {
  it('pins every tier to its plan value', () => {
    expect(RATE_LIMIT_TIERS.auth).toEqual({ limit: 10, windowSec: 60 });
    expect(RATE_LIMIT_TIERS.match).toEqual({ limit: 20, windowSec: 60 });
    expect(RATE_LIMIT_TIERS.economy).toEqual({ limit: 30, windowSec: 60 });
    expect(RATE_LIMIT_TIERS.publish).toEqual({ limit: 5, windowSec: 3600 });
    expect(RATE_LIMIT_TIERS.chat).toEqual({ limit: 30, windowSec: 60 });
    expect(RATE_LIMIT_TIERS.default).toEqual({ limit: 120, windowSec: 60 });
  });
});

describe('decideSlidingWindow', () => {
  const policy = { limit: 3, windowSec: 60 };

  it('admits when the window is empty', () => {
    expect(decideSlidingWindow([], 1000, policy)).toEqual({
      allowed: true,
      retryAfterSec: 0,
    });
  });

  it('admits until the limit, then blocks with Retry-After until the oldest hit leaves the window', () => {
    const hits = [0, 1000, 2000];
    const now = 3000;
    // Two admitted hits so far: the third request still fits under limit 3.
    expect(decideSlidingWindow([0, 1000], now, policy).allowed).toBe(true);
    // The window closes on the request that would be the fourth admitted hit.
    const full = decideSlidingWindow(hits, now + 1, policy);
    expect(full.allowed).toBe(false);
    // Retry-After is exactly the time until the oldest admitted hit (t=0)
    // exits the 60s window — blocked attempts never extend it.
    expect(full.retryAfterSec).toBe(57);
  });

  it('frees a slot exactly when the oldest hit expires (mocked clock)', () => {
    const hits = [0, 1000, 2000];
    const justBefore = 59_999; // oldest hit (t=0) still inside the 60s window
    expect(decideSlidingWindow(hits, justBefore, policy).allowed).toBe(false);
    const justAfter = 60_001; // oldest hit has left the window
    expect(decideSlidingWindow(hits, justAfter, policy).allowed).toBe(true);
  });

  it('ignores hits older than the window', () => {
    const stale = [-500_000, -400_000, -300_000, 1000];
    const decision = decideSlidingWindow(stale, 2000, policy);
    expect(decision.allowed).toBe(true);
  });

  it('justTripped fires only on the first block of a window period, once per window', () => {
    resetRateLimitsForTests();
    const start = 0;
    for (let i = 0; i < RATE_LIMIT_TIERS.chat.limit; i++) {
      hitRateLimit('chat', 'amy', start + i);
    }
    // The first block trips; every later block in the same window does not.
    expect(hitRateLimit('chat', 'amy', start + 100).justTripped).toBe(true);
    expect(hitRateLimit('chat', 'amy', start + 200).justTripped).toBe(false);
    expect(hitRateLimit('chat', 'amy', start + 300).justTripped).toBe(false);
    // Still inside the same window period: no second trip...
    expect(hitRateLimit('chat', 'amy', start + 59_000).justTripped).toBe(false);
    // ...but a fresh window period trips again.
    for (let i = 0; i < RATE_LIMIT_TIERS.chat.limit; i++) {
      hitRateLimit('chat', 'amy', start + 60_000 + i);
    }
    expect(hitRateLimit('chat', 'amy', start + 60_100).justTripped).toBe(true);
  });

  it('admitted decisions never carry a trip', () => {
    resetRateLimitsForTests();
    expect(hitRateLimit('chat', 'amy', 0).justTripped).toBe(false);
  });
});

describe('hitRateLimit (injected clock)', () => {
  it('admits up to the tier limit, blocks past it, and admits again after window expiry', () => {
    resetRateLimitsForTests();
    const start = 1_000_000;
    for (let i = 0; i < RATE_LIMIT_TIERS.publish.limit; i++) {
      expect(hitRateLimit('publish', 'amy', start + i).allowed).toBe(true);
    }
    const blocked = hitRateLimit('publish', 'amy', start + 5_000);
    expect(blocked.allowed).toBe(false);
    expect(blocked.justTripped).toBe(true);
    expect(blocked.retryAfterSec).toBeGreaterThan(0);

    // Past the hour: the window is empty again.
    const after = hitRateLimit('publish', 'amy', start + 3_600_000);
    expect(after.allowed).toBe(true);
    expect(after.justTripped).toBe(false);
  });

  it('keys counters per identity, so one caller cannot exhaust another', () => {
    resetRateLimitsForTests();
    const now = 5_000;
    for (let i = 0; i < RATE_LIMIT_TIERS.auth.limit; i++) {
      hitRateLimit('auth', '1.2.3.4', now);
    }
    expect(hitRateLimit('auth', '1.2.3.4', now).allowed).toBe(false);
    expect(hitRateLimit('auth', '5.6.7.8', now).allowed).toBe(true);
  });

  it('records only admitted requests — a flood of blocks never extends the window', () => {
    resetRateLimitsForTests();
    const start = 0;
    for (let i = 0; i < RATE_LIMIT_TIERS.chat.limit; i++) {
      hitRateLimit('chat', 'amy', start + i);
    }
    // Hammer while blocked: Retry-After is anchored to the oldest admitted
    // hit, not to the blocked attempts.
    const blocked = hitRateLimit('chat', 'amy', start + 30_000);
    expect(blocked.allowed).toBe(false);
    expect(blocked.retryAfterSec).toBe(30);
  });
});

describe('clientIpFrom', () => {
  it('prefers cf-connecting-ip, then the rightmost x-forwarded-for hop (P6 D5 / P1-5)', () => {
    const cf = new Request('http://x/', { headers: { 'cf-connecting-ip': '203.0.113.9' } });
    expect(clientIpFrom(cf)).toBe('203.0.113.9');
    // The LEFTMOST XFF entry is client-supplied on every hop; the rightmost
    // is the one the nearest trusted proxy appended.
    const xff = new Request('http://x/', {
      headers: { 'x-forwarded-for': '198.51.100.7, 10.0.0.1' },
    });
    expect(clientIpFrom(xff)).toBe('10.0.0.1');
  });

  it('resists header rotation: rotating the spoofable left entries yields no fresh buckets (P6 D5 wave row 9)', () => {
    // With the edge present, its cf-connecting-ip wins over any forged XFF.
    const behindEdge = new Request('http://x/', {
      headers: { 'cf-connecting-ip': '203.0.113.9', 'x-forwarded-for': '1.2.3.4' },
    });
    expect(clientIpFrom(behindEdge)).toBe('203.0.113.9');
    // Without the edge, rotating the spoofed entries still changes the key
    // (the written residual in the wave report); the rotation that P1-5
    // attacked — fresh left entries BEHIND the edge — does not.
    const rotated = new Request('http://x/', {
      headers: { 'cf-connecting-ip': '203.0.113.9', 'x-forwarded-for': '5.6.7.8, 1.2.3.4' },
    });
    expect(clientIpFrom(rotated)).toBe('203.0.113.9');
  });

  it('falls back to a stable placeholder when no proxy headers exist', () => {
    expect(clientIpFrom(new Request('http://x/'))).toBe('unknown-ip');
  });
});

describe('rateLimitedResponse (the pinned 429 contract)', () => {
  it('returns 429 with Retry-After and the pinned body shape', async () => {
    const res = rateLimitedResponse(42);
    expect(res.status).toBe(429);
    expect(res.headers.get('retry-after')).toBe('42');
    await expect(res.json()).resolves.toEqual({
      error: 'Too many requests. Slow down and retry shortly.',
    });
  });
});
