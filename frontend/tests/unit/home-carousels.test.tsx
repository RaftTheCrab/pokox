// OD-1 D6 — Home carousel composition. Rendered with react-dom/server's
// renderToString (game-card-like-badge.test.tsx pattern): with feedback data
// the home feed shows TWO distinct headings — "Recommended For You" (grid
// order) and "Up-and-Coming" (velocity order) — and without it the
// Up-and-Coming carousel is honestly absent.
import { describe, expect, it } from 'vitest';
import { renderToString } from 'react-dom/server';
import { HomeFeed } from '@/app/(public)/home/HomeFeed';
import { UP_AND_COMING_TITLE } from '@/lib/carousels';
import type { GameEntry } from '@/lib/data/catalog';

function game(word: string, title: string): GameEntry {
  return {
    word,
    title,
    creator: 'Poko Studio',
    description: `The ${title} experience.`,
    genre: 'Co-op',
    category: 'co-op',
    tags: [],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
  };
}

const GAMES: GameEntry[] = [
  game('bakery', 'Poko Bakery'),
  game('playground', 'Poko Playground'),
  game('arcade', 'Poko Arcade'),
];

// Velocity order differs from the grid (catalog) order above.
const UP_AND_COMING: GameEntry[] = [GAMES[2], GAMES[1], GAMES[0]];

function renderFeed(games: readonly GameEntry[], upAndComing: readonly GameEntry[]): string {
  return renderToString(
    <HomeFeed games={games} upAndComing={upAndComing} catalogReachable />,
  );
}

function sectionFor(html: string, label: string): string {
  const match = html.match(new RegExp(`<section[^>]*aria-label="${label}"[\\s\\S]*?</section>`));
  expect(match, `no section labelled "${label}" rendered`).not.toBeNull();
  return match![0];
}

describe('HomeFeed carousels (D6)', () => {
  it('renders two distinct headings when feedback data exists', () => {
    const html = renderFeed(GAMES, UP_AND_COMING);
    expect(html).toContain('Recommended For You');
    expect(html).toContain(UP_AND_COMING_TITLE);
  });

  it('orders the Up-and-Coming row by like velocity, not grid order', () => {
    const html = renderFeed(GAMES, UP_AND_COMING);
    const section = sectionFor(html, UP_AND_COMING_TITLE);
    const arcade = section.indexOf('Poko Arcade');
    const playground = section.indexOf('Poko Playground');
    const bakery = section.indexOf('Poko Bakery');
    expect(arcade).toBeGreaterThan(-1);
    expect(arcade).toBeLessThan(playground);
    expect(playground).toBeLessThan(bakery);
  });

  it('keeps Recommended For You in grid (catalog) order', () => {
    const html = renderFeed(GAMES, UP_AND_COMING);
    const section = sectionFor(html, 'Recommended For You');
    const bakery = section.indexOf('Poko Bakery');
    const playground = section.indexOf('Poko Playground');
    const arcade = section.indexOf('Poko Arcade');
    expect(bakery).toBeGreaterThan(-1);
    expect(bakery).toBeLessThan(playground);
    expect(playground).toBeLessThan(arcade);
  });

  it('renders no Up-and-Coming heading when no game has recent likes', () => {
    const html = renderFeed(GAMES, []);
    expect(html).toContain('Recommended For You');
    expect(html).not.toContain(UP_AND_COMING_TITLE);
  });
});
