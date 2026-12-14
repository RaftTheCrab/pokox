import { describe, expect, it } from 'vitest';
import { findGameByWord, searchGames } from '@/lib/data/catalog';

describe('game catalog', () => {
  it('finds games by word case-insensitively', () => {
    expect(findGameByWord('bakery')?.title).toBe('Poko Bakery');
    expect(findGameByWord('PLAYGROUND')?.title).toBe('Poko Playground');
    expect(findGameByWord('nonexistent')).toBeUndefined();
  });

  it('filters games by search query', () => {
    expect(searchGames('bakery')).toHaveLength(1);
    expect(searchGames('physics')).toHaveLength(1);
    expect(searchGames('')).toHaveLength(2);
  });
});
