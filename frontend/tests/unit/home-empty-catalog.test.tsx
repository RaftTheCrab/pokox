// Empty-catalog home presentation (todo_O7ouPn1G). A reachable control plane
// with ZERO games must not render category shelf headings with nothing under
// them, and its copy must not claim the catalog service is unreachable —
// that was the reachable-but-empty vs unreachable conflation. Same
// renderToString pattern as home-carousels.test.tsx.
import { describe, expect, it } from 'vitest';
import { renderToString } from 'react-dom/server';
import { HomeFeed } from '@/app/(public)/home/HomeFeed';
import { homeCatalogEmptyState, homeCatalogUnreachableState } from '@/lib/ui/empty-states';
import type { GameEntry } from '@/lib/data/catalog';

function game(word: string, title: string, category: GameEntry['category']): GameEntry {
  return {
    word,
    title,
    creator: 'Poko Studio',
    description: `The ${title} experience.`,
    genre: 'Co-op',
    category,
    tags: [],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
  };
}

function renderFeed(props: {
  games: readonly GameEntry[];
  catalogReachable: boolean;
}): string {
  return renderToString(
    <HomeFeed games={props.games} upAndComing={[]} catalogReachable={props.catalogReachable} />,
  );
}

describe('HomeFeed with a zero-games catalog', () => {
  it('renders the EmptyState with the publish CTA and no unreachable copy', () => {
    const html = renderFeed({ games: [], catalogReachable: true });
    expect(html).toContain(homeCatalogEmptyState().heading);
    expect(html).toContain('Publish your first game in Studio');
    expect(html).toContain('href="/app/studio"');
    expect(html).not.toContain('isn’t reachable');
  });

  it('renders no category shelf headings', () => {
    const html = renderFeed({ games: [], catalogReachable: true });
    expect(html).not.toContain('Browse by category');
    expect(html).not.toContain('category-block');
    // None of the shelf headings leak through.
    expect(html).not.toContain('Obby');
    expect(html).not.toContain('Roleplay');
    expect(html).not.toContain('Tycoon');
    expect(html).not.toContain('Simulator');
  });
});

describe('HomeFeed when the catalog is unreachable', () => {
  it('keeps its own distinct copy — no publish CTA, no "empty catalog" phrasing', () => {
    const html = renderFeed({ games: [], catalogReachable: false });
    expect(html).toContain(homeCatalogUnreachableState().heading);
    expect(html).toContain('href="/status"');
    expect(html).not.toContain('No games yet');
    expect(html).not.toContain('Publish your first game in Studio');
  });
});

describe('HomeFeed with a populated catalog', () => {
  const GAMES = [
    game('bakery', 'Poko Bakery', 'co-op'),
    game('obby', 'Poko Obby', 'obby'),
  ];

  it('still renders the category shelves and no EmptyState', () => {
    const html = renderFeed({ games: GAMES, catalogReachable: true });
    expect(html).toContain('Browse by category');
    expect(html).toContain('Poko Bakery');
    expect(html).not.toContain('No games yet');
    expect(html).not.toContain('isn’t reachable');
  });
});
