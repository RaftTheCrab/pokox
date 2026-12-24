import { describe, expect, it } from 'vitest';
import { buildCarouselRows } from '@/lib/carousels';
import type { GameEntry } from '@/lib/data/catalog';

const CATALOG_GAMES: GameEntry[] = [
  {
    word: 'bakery',
    title: 'Poko Bakery',
    creator: 'PokoX',
    description: 'A little bakery.',
    genre: 'Co-op',
    category: 'co-op',
    tags: ['Co-op'],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
  },
  {
    word: 'playground',
    title: 'Poko Playground',
    creator: 'PokoX',
    description: 'A physics sandbox.',
    genre: 'Sandbox',
    category: 'sandbox',
    tags: ['Sandbox'],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
  },
];

describe('buildCarouselRows', () => {
  it('derives the recommended row from the passed games only', () => {
    const rows = buildCarouselRows(CATALOG_GAMES);
    expect(rows).toHaveLength(1);
    expect(rows[0].title).toBe('Recommended For You');
    expect(rows[0].games).toEqual(CATALOG_GAMES);
  });

  it('builds the Continue row only from catalog games named in recents', () => {
    const rows = buildCarouselRows(CATALOG_GAMES, ['playground', 'not-a-real-word']);
    expect(rows).toHaveLength(2);
    expect(rows[1].title).toBe('Continue');
    expect(rows[1].games.map((g) => g.word)).toEqual(['playground']);
  });

  it('omits the Continue row when recents are empty', () => {
    expect(buildCarouselRows(CATALOG_GAMES, [])).toHaveLength(1);
  });

  it('never invents games: unknown recent words are dropped', () => {
    const rows = buildCarouselRows(CATALOG_GAMES, ['nonexistent']);
    expect(rows).toHaveLength(1);
  });
});
