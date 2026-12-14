import { describe, expect, it } from 'vitest';
import { buildFriendMenu } from '@/lib/social/friend-menu';

describe('buildFriendMenu', () => {
  it('enables Join when the friend is in a catalog game', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'playing', gameTitle: 'Poko Bakery' });
    const join = actions.find((action) => action.key === 'join');
    expect(join?.enabled).toBe(true);
    expect(join?.href).toBe('/games/bakery');
  });

  it('disables Join when the game is unknown instead of faking a link', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'playing', gameTitle: 'Some Custom World' });
    const join = actions.find((action) => action.key === 'join');
    expect(join?.enabled).toBe(false);
    expect(join?.href).toBe('#');
  });

  it('disables Join when the friend is not playing', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'online' });
    const join = actions.find((action) => action.key === 'join');
    expect(join?.enabled).toBe(false);
  });

  it('always offers Chat and View Profile', () => {
    const actions = buildFriendMenu({ username: 'amy', status: 'offline' });
    expect(actions.find((action) => action.key === 'chat')).toMatchObject({ href: '/social', enabled: true });
    expect(actions.find((action) => action.key === 'profile')).toMatchObject({ href: '/avatar', enabled: true });
  });
});
