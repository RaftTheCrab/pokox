import { describe, expect, it } from 'vitest';
import { isFavorite, readFavoriteWords, toggleFavoriteWord, type StorageLike } from '@/lib/games/favorites';

function fakeStorage(initial: Record<string, string> = {}): StorageLike {
  const map = new Map(Object.entries(initial));
  return {
    getItem: (key) => (map.has(key) ? (map.get(key) as string) : null),
    setItem: (key, value) => void map.set(key, value),
  };
}

describe('favorites', () => {
  it('returns empty with no storage or empty state', () => {
    expect(readFavoriteWords(null)).toEqual([]);
    expect(readFavoriteWords(fakeStorage())).toEqual([]);
  });

  it('toggles a word on and off', () => {
    const storage = fakeStorage();
    expect(toggleFavoriteWord('bakery', storage)).toBe(true);
    expect(isFavorite('bakery', storage)).toBe(true);
    expect(toggleFavoriteWord('bakery', storage)).toBe(false);
    expect(isFavorite('bakery', storage)).toBe(false);
  });

  it('ignores malformed stored data instead of throwing', () => {
    const storage = fakeStorage({ pokox_favorites: 'not json' });
    expect(readFavoriteWords(storage)).toEqual([]);
    expect(toggleFavoriteWord('bakery', storage)).toBe(true);
  });
});
