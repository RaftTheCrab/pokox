import { describe, expect, it } from 'vitest';
import { buildCarouselRows, buildUpAndComingRow } from '@/lib/carousels';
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
  it('emits only the Continue row — Recommended For You is rendered server-side', () => {
    const rows = buildCarouselRows(CATALOG_GAMES, ['playground']);
    expect(rows).toHaveLength(1);
    expect(rows[0].title).toBe('Continue');
    expect(rows[0].games.map((g) => g.word)).toEqual(['playground']);
  });

  it('builds the Continue row only from catalog games named in recents', () => {
    const rows = buildCarouselRows(CATALOG_GAMES, ['playground', 'not-a-real-word']);
    expect(rows).toHaveLength(1);
    expect(rows[0].title).toBe('Continue');
    expect(rows[0].games.map((g) => g.word)).toEqual(['playground']);
  });

  it('omits rows entirely when recents are empty', () => {
    expect(buildCarouselRows(CATALOG_GAMES, [])).toHaveLength(0);
  });

  it('never invents games: unknown recent words are dropped', () => {
    expect(buildCarouselRows(CATALOG_GAMES, ['nonexistent'])).toHaveLength(0);
  });
});

describe('buildUpAndComingRow (D6)', () => {
  it('is null when no game has recent likes — no fabricated ranking', () => {
    expect(buildUpAndComingRow(CATALOG_GAMES, new Map())).toBeNull();
    expect(buildUpAndComingRow(CATALOG_GAMES, new Map([['bakery', 0]]))).toBeNull();
  });

  it('ranks by recent like velocity, descending', () => {
    const row = buildUpAndComingRow(
      CATALOG_GAMES,
      new Map([['bakery', 2], ['playground', 5]]),
    );
    expect(row?.title).toBe('Up-and-Coming');
    expect(row?.games.map((g) => g.word)).toEqual(['playground', 'bakery']);
  });

  it('breaks ties by catalog order', () => {
    const row = buildUpAndComingRow(
      CATALOG_GAMES,
      new Map([['playground', 3], ['bakery', 3]]),
    );
    expect(row?.games.map((g) => g.word)).toEqual(['bakery', 'playground']);
  });

  it('excludes games absent from the velocity map', () => {
    const row = buildUpAndComingRow(CATALOG_GAMES, new Map([['playground', 1]]));
    expect(row?.games.map((g) => g.word)).toEqual(['playground']);
  });
});
