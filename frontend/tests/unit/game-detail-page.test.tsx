import { createElement } from 'react';
import { renderToStaticMarkup } from 'react-dom/server';
import { describe, expect, it, vi } from 'vitest';

// The detail page is a server component over the catalog boundary; mocked
// here so the static render exercises the real markup (creator line, tab
// structure) without a control plane.
const catalogGame = {
  word: 'bakery',
  title: 'Poko Bakery',
  creator: 'Amy',
  description: 'Bake together in the Poko Bakery.',
  genre: 'Co-op',
  category: 'co-op',
  tags: ['cozy'],
  playing: null,
  cap: 20,
  platforms: ['Windows'],
  offlineSupported: true,
  likePct: null,
};

vi.mock('@/lib/data/catalog-server', () => ({
  fetchCatalogGames: vi.fn(async () => [catalogGame]),
}));

import GameDetailPage from '@/app/(public)/games/[word]/page';

describe('game detail page', () => {
  it('renders the title and creator line', async () => {
    const page = await GameDetailPage({ params: Promise.resolve({ word: 'bakery' }) });
    const html = renderToStaticMarkup(page);
    expect(html).toContain('Poko Bakery');
    expect(html).toContain('By Amy');
  });

  it('renders the About/Store/Servers tab structure with its aria labels', async () => {
    const page = await GameDetailPage({ params: Promise.resolve({ word: 'bakery' }) });
    const html = renderToStaticMarkup(page);
    expect(html).toContain('aria-label="Experience details"');
    expect(html).toContain('role="tablist"');
    // All three tabs render as buttons; only the active tab's panel is mounted.
    for (const tab of ['About', 'Store', 'Servers']) {
      expect(html).toContain(`>${tab}</button>`);
    }
    expect(html).toContain('aria-selected="true"');
    expect(html).toContain('role="tabpanel" aria-label="About"');
  });

  it('renders the play affordance for the game', async () => {
    const page = await GameDetailPage({ params: Promise.resolve({ word: 'bakery' }) });
    const html = renderToStaticMarkup(page);
    expect(html).toContain('aria-label="Play"');
  });

  it('renders the catalog facts it actually has (genre, capacity, platform)', async () => {
    const page = await GameDetailPage({ params: Promise.resolve({ word: 'bakery' }) });
    const html = renderToStaticMarkup(page);
    expect(html).toContain('Co-op');
    expect(html).toContain('Up to 20 players');
    expect(html).toContain('Windows');
  });

  it('hides the like badge when no vote aggregate exists (never a fabricated percentage)', async () => {
    const page = await GameDetailPage({ params: Promise.resolve({ word: 'bakery' }) });
    const html = renderToStaticMarkup(page);
    expect(html).not.toContain('like-badge');
  });
});
