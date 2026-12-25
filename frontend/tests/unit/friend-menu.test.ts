import { describe, expect, it } from 'vitest';
import { buildFriendMenu } from '@/lib/social/friend-menu';
import { catalogRowToGameEntry, type CatalogRow } from '@/lib/data/catalog';

const row = (overrides: Partial<CatalogRow>): CatalogRow => ({
  game_id: 'game_bakery',
  live_word: 'bakery',
  title: 'Poko Bakery',
  ...overrides,
});

const catalog = [
  catalogRowToGameEntry(row({})),
  catalogRowToGameEntry(row({ game_id: 'game_playground', live_word: 'playground', title: 'Poko Playground' })),
];

describe('buildFriendMenu', () => {
  it('enables Join when the friend is in a catalog game', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'playing', gameTitle: 'Poko Bakery' }, catalog);
    const join = actions.find((action) => action.key === 'join');
    expect(join?.enabled).toBe(true);
    expect(join?.href).toBe('/games/bakery');
  });

  it('disables Join when the game is unknown instead of faking a link', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'playing', gameTitle: 'Some Custom World' }, catalog);
    const join = actions.find((action) => action.key === 'join');
    expect(join?.enabled).toBe(false);
    expect(join?.href).toBe('#');
  });

  it('disables Join when the friend is not playing', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'online' }, catalog);
    const join = actions.find((action) => action.key === 'join');
    expect(join?.enabled).toBe(false);
  });

  it('always offers Chat and View Profile', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'offline' }, catalog);
    expect(actions.find((action) => action.key === 'chat')).toMatchObject({ href: '/messages', enabled: true });
    expect(actions.find((action) => action.key === 'profile')).toMatchObject({ href: '/users/amy', enabled: true });
  });
});
