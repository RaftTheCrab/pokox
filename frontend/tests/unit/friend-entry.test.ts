import { describe, expect, it } from 'vitest';
import {
  mapFriendPresence,
  SOCIAL_COOKIE_NAME,
  type FriendEntry,
  type WorkerPresenceRow,
} from '@/lib/social/friend-entry';

const friend = (over: Partial<FriendEntry> = {}): FriendEntry => ({
  username: 'Alice',
  status: 'offline',
  ...over,
});

const row = (over: Partial<WorkerPresenceRow> = {}): WorkerPresenceRow => ({
  user_id: 'Alice',
  state: 'online',
  game_id: null,
  last_seen: 1_000_000,
  ...over,
});

describe('mapFriendPresence', () => {
  it('marks friends with no presence row offline', () => {
    expect(mapFriendPresence(friend(), [])).toEqual({ username: 'Alice', status: 'offline' });
  });

  it('maps an online row to status online', () => {
    expect(mapFriendPresence(friend(), [row()])).toMatchObject({ status: 'online' });
  });

  it('maps an in-game row to playing with the game word', () => {
    const mapped = mapFriendPresence(friend({ gameTitle: 'Poko Bakery' }), [
      row({ state: 'in-game', game_id: 'poko-arena' }),
    ]);
    expect(mapped.status).toBe('playing');
    expect(mapped.gameWord).toBe('poko-arena');
  });

  it('matches usernames case-insensitively', () => {
    expect(mapFriendPresence(friend(), [row({ user_id: 'aLiCe' })]).status).toBe('online');
  });

  it('only consumes the row that belongs to the friend', () => {
    const mapped = mapFriendPresence(friend({ username: 'Bob' }), [row()]);
    expect(mapped.status).toBe('offline');
  });
});

describe('SOCIAL_COOKIE_NAME', () => {
  it('stays the signed friends cookie the social route writes', () => {
    expect(SOCIAL_COOKIE_NAME).toBe('pokox_friends');
  });
});
