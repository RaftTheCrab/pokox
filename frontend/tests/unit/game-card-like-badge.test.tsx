// OD-1 D1 — Like-badge component tests. Rendered with react-dom/server's
// renderToString (node environment, no browser): the badge shows the real
// aggregate ("87%") when votes exist, and renders nothing — not a fabricated
// 0% — when a game has zero or unknown votes.
import { describe, expect, it } from 'vitest';
import { renderToString } from 'react-dom/server';
import { LikeBadge } from '@/components/games/LikeBadge';
import { GameCard } from '@/components/games/GameCard';
import type { GameEntry } from '@/lib/data/catalog';

function game(overrides: Partial<GameEntry> = {}): GameEntry {
  return {
    word: 'bakery',
    title: 'Bakery',
    creator: 'Poko Studio',
    description: 'Co-op baking.',
    genre: 'Co-op',
    category: 'co-op',
    tags: [],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
    ...overrides,
  };
}

describe('LikeBadge', () => {
  it('renders the real aggregate as "87%"', () => {
    const html = renderToString(<LikeBadge word="bakery" likePct={87} />);
    expect(html).toContain('like-badge');
    expect(html).toContain('87%');
  });

  it('renders nothing at 0 votes (likePct null) — never a fabricated 0%', () => {
    const html = renderToString(<LikeBadge word="bakery" likePct={null} />);
    expect(html).not.toContain('like-badge');
    expect(html).toBe('');
  });

  it('renders nothing when no aggregate was provided', () => {
    const html = renderToString(<LikeBadge word="bakery" />);
    expect(html).toBe('');
  });
});

describe('GameCard with the like badge', () => {
  it('shows the badge on the card when the game has votes', () => {
    const html = renderToString(<GameCard game={game({ likePct: 87 })} />);
    expect(html).toContain('87%');
    expect(html).toContain('like-badge');
  });

  it('hides the badge on a zero-vote game', () => {
    const html = renderToString(<GameCard game={game({ likePct: null })} />);
    expect(html).not.toContain('like-badge');
    expect(html).not.toContain('%');
  });

  it('hides the badge when no aggregate reached the card (store failure)', () => {
    const html = renderToString(<GameCard game={game()} />);
    expect(html).not.toContain('like-badge');
  });
});
