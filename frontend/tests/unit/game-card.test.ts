// D2 — GameCard renders the resolved creator. Rendered through
// react-dom/server (no DOM environment needed): a card fed a display-name
// join shows the human name and never a raw developer_id, and the missing
// account case shows the honest "Unknown creator" fallback.
import { describe, expect, it } from 'vitest';
import React from 'react';
import { renderToString } from 'react-dom/server';
import { GameCard } from '@/components/games/GameCard';
import { catalogRowToGameEntry, type CatalogRow } from '@/lib/data/catalog';

const catalogRow = (overrides: Partial<CatalogRow>): CatalogRow => ({
  game_id: 'game_bakery',
  live_word: 'bakery',
  title: 'Poko Bakery',
  description: 'A little bakery. A lot to do.',
  developer_id: 'u_amy',
  ...overrides,
});

function renderCard(game: ReturnType<typeof catalogRowToGameEntry>): string {
  return renderToString(React.createElement(GameCard, { game }));
}

describe('GameCard creator line (D2)', () => {
  it('shows the display name from the join, not the raw developer_id', () => {
    const game = catalogRowToGameEntry(catalogRow({}), new Map([['u_amy', 'Amy Pond']]));
    const html = renderCard(game);
    expect(html).toContain('Amy Pond');
    expect(html).not.toContain('u_amy');
    expect(html).toMatch(/By (<!-- -->)?Amy Pond/);
  });

  it('falls back to Unknown creator when the account row is missing', () => {
    const game = catalogRowToGameEntry(catalogRow({ developer_id: 'u_ghost' }), new Map());
    const html = renderCard(game);
    expect(html).toContain('Unknown creator');
    expect(html).not.toContain('u_ghost');
  });
});
