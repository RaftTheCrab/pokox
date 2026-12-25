import { describe, expect, it } from 'vitest';
import { privateNoStoreHeaders, publicCacheHeaders, TtlCache } from '@/lib/server/bff-cache';

describe('TtlCache', () => {
  it('returns cached value before expiry and undefined after expiry', () => {
    const cache = new TtlCache<string>(10);
    cache.set('k1', 'v1', 30, 1000);
    expect(cache.get('k1', 1500)).toBe('v1');
    expect(cache.get('k1', 31_000)).toBeUndefined();
  });

  it('evicts the oldest entry when maxEntries cap is reached', () => {
    const cache = new TtlCache<number>(2);
    cache.set('a', 1, 60, 0);
    cache.set('b', 2, 60, 0);
    cache.set('c', 3, 60, 0);
    expect(cache.get('a', 100)).toBeUndefined();
    expect(cache.get('b', 100)).toBe(2);
    expect(cache.get('c', 100)).toBe(3);
  });
});

describe('BFF cache header helpers', () => {
  it('builds public SWR headers with nosniff', () => {
    expect(publicCacheHeaders(30, 60)).toEqual({
      'Cache-Control': 'public, max-age=30, s-maxage=30, stale-while-revalidate=60',
      'X-Content-Type-Options': 'nosniff',
    });
  });

  it('builds private no-store headers with nosniff', () => {
    expect(privateNoStoreHeaders()).toEqual({
      'Cache-Control': 'private, no-store, max-age=0',
      'X-Content-Type-Options': 'nosniff',
    });
  });
});
