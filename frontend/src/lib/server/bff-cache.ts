/**
 * Bounded per-isolate TTL cache & Cache-Control header helpers for BFF routes.
 * Safe for Cloudflare Workers (OpenNext) and local Next.js dev — caps entry
 * count so a flood of unique query keys cannot grow isolate memory unboundedly.
 */

interface CacheEntry<T> {
  value: T;
  expiresAt: number;
}

const DEFAULT_MAX_ENTRIES = 250;

export class TtlCache<T> {
  private readonly store = new Map<string, CacheEntry<T>>();
  private readonly maxEntries: number;

  constructor(maxEntries: number = DEFAULT_MAX_ENTRIES) {
    this.maxEntries = maxEntries;
  }

  get(key: string, nowMs: number = Date.now()): T | undefined {
    const entry = this.store.get(key);
    if (!entry) return undefined;
    if (entry.expiresAt <= nowMs) {
      this.store.delete(key);
      return undefined;
    }
    return entry.value;
  }

  set(key: string, value: T, ttlSec: number, nowMs: number = Date.now()): void {
    if (this.store.size >= this.maxEntries) {
      // Evict oldest insertion first (Map preserves insertion order)
      const firstKey = this.store.keys().next().value;
      if (firstKey !== undefined) {
        this.store.delete(firstKey);
      }
    }
    this.store.set(key, {
      value,
      expiresAt: nowMs + ttlSec * 1000,
    });
  }
}

export function publicCacheHeaders(maxAgeSec: number, swrSec: number = maxAgeSec * 2): HeadersInit {
  return {
    'Cache-Control': `public, max-age=${maxAgeSec}, s-maxage=${maxAgeSec}, stale-while-revalidate=${swrSec}`,
    'X-Content-Type-Options': 'nosniff',
  };
}

export function privateNoStoreHeaders(): HeadersInit {
  return {
    'Cache-Control': 'private, no-store, max-age=0',
    'X-Content-Type-Options': 'nosniff',
  };
}
