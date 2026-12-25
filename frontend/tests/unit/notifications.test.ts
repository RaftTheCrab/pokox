// OD-1 D3 — Notifications route tests. The session/CSRF/store boundaries are
// mocked (routes-contract.test.ts discipline); the favorite route's pg client
// is faked with a query-text dispatcher so the test asserts the actual INSERT
// the route issues — a favorite event creates exactly one notification row
// addressed to the resolved creator account.
import { beforeEach, describe, expect, it, vi } from 'vitest';

let sessionValue: { username: string } | null = null;

vi.mock('@/lib/auth/session', () => ({
  getServerSession: async () => sessionValue,
}));

vi.mock('@/lib/security/csrf', () => ({
  isSameOriginRequest: vi.fn(() => sameOrigin),
}));

let sameOrigin = true;

// The notification store is the boundary the GET/POST routes own; the favorite
// route bypasses it (single-transaction creator resolution + insert) and is
// exercised through the fake pg client below.
const storeCalls: { recipient: string; type: string; payload: unknown }[] = [];
let unreadCount = 0;
let listedNotifications: unknown[] = [];
let markedRead = 0;

vi.mock('@/lib/server/notification-store', () => ({
  listNotifications: vi.fn(async () => listedNotifications),
  countUnreadNotifications: vi.fn(async () => unreadCount),
  markAllNotificationsRead: vi.fn(async () => {
    const flipped = markedRead;
    markedRead = 0;
    unreadCount = 0;
    return flipped;
  }),
  recordNotification: vi.fn(async (event: { recipientUsername: string; type: string; payload: unknown }) => {
    storeCalls.push({ recipient: event.recipientUsername, type: event.type, payload: event.payload });
  }),
}));

// Fake pg: dispatches on SQL text. The account lookup resolves 'Amy'; the
// notifications INSERT is recorded so the test can assert the row's shape.
interface FakeInsert {
  sql: string;
  params: unknown[];
}
let favoriteInserts: FakeInsert[] = [];
let creatorRows: { user_id: string }[] = [{ user_id: 'u-amy' }];

vi.mock('@/lib/server/pg', () => ({
  ensureSchema: vi.fn(async () => undefined),
  withFreshRead: vi.fn(async (fn: (client: unknown) => Promise<unknown>) => {
    const client = {
      query: vi.fn(async (sql: string, params: unknown[] = []) => {
        if (/FROM pokox_accounts/.test(sql)) {
          return { rows: creatorRows, rowCount: creatorRows.length };
        }
        if (/INSERT INTO portal\.notifications/.test(sql)) {
          favoriteInserts.push({ sql, params });
          return { rows: [], rowCount: 1 };
        }
        throw new Error(`unexpected query in test: ${sql.slice(0, 60)}`);
      }),
    };
    return fn(client);
  }),
}));

// The social route's friend store is a boundary here — the friend-edge SQL is
// economy-ledger territory, not this suite's subject. Only the notification
// emission the route performs on top of it is under test.
let addFriendResult: 'pending' | 'accepted' | 'exists' | 'self' | 'not_found' | 'limit' = 'pending';
vi.mock('@/lib/server/store', () => ({
  addFriend: vi.fn(async () => addFriendResult),
  listFriends: vi.fn(async () => []),
  listFriendRequests: vi.fn(async () => ({ incoming: [], outgoing: [] })),
  acceptFriendRequest: vi.fn(async () => true),
  declineFriendRequest: vi.fn(async () => true),
  cancelFriendRequest: vi.fn(async () => true),
  removeFriend: vi.fn(async () => true),
  searchPlayers: vi.fn(async () => []),
}));

vi.mock('@/lib/data/catalog-server', () => ({
  fetchCatalogGames: vi.fn(async () => [
    {
      word: 'bakery',
      title: 'Poko Bakery',
      creator: 'Amy',
      description: '',
      genre: 'Co-op',
      category: 'co-op',
      tags: [],
      playing: null,
      cap: 20,
      platforms: ['Windows'],
      offlineSupported: true,
    },
  ]),
}));

import { GET as notificationsGET, POST as notificationsPOST } from '@/app/api/player/notifications/route';
import { POST as favoritePOST } from '@/app/api/games/[word]/favorite/route';
import { resetRateLimitsForTests } from '@/lib/security/rate-limit';

function jsonReq(url: string, body: unknown = {}): Request {
  return new Request(url, {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify(body),
  });
}

beforeEach(() => {
  sessionValue = null;
  sameOrigin = true;
  storeCalls.length = 0;
  favoriteInserts = [];
  creatorRows = [{ user_id: 'u-amy' }];
  addFriendResult = 'pending';
  unreadCount = 0;
  listedNotifications = [];
  markedRead = 0;
  resetRateLimitsForTests();
  vi.clearAllMocks();
});

// -- GET /api/player/notifications -------------------------------------------

describe('GET /api/player/notifications', () => {
  it('signed out: honest empty shape, no store calls', async () => {
    const res = await notificationsGET();
    expect(res.status).toBe(200);
    expect(await res.json()).toEqual({ authenticated: false, notifications: [], unread: 0 });
  });

  it('signed in: list + unread badge in one response', async () => {
    sessionValue = { username: 'amy' };
    unreadCount = 2;
    listedNotifications = [
      { id: '7', type: 'friend', payload: { actor: 'Ben' }, readAt: null, createdAt: '2026-12-24T00:00:00.000Z' },
    ];
    const res = await notificationsGET();
    expect(res.status).toBe(200);
    expect(await res.json()).toEqual({
      authenticated: true,
      notifications: [
        { id: '7', type: 'friend', payload: { actor: 'Ben' }, readAt: null, createdAt: '2026-12-24T00:00:00.000Z' },
      ],
      unread: 2,
    });
  });
});

// -- POST /api/player/notifications (mark-read) -------------------------------

describe('POST /api/player/notifications (mark-read)', () => {
  it('cross-origin request is blocked', async () => {
    sameOrigin = false;
    const res = await notificationsPOST(jsonReq('http://x/api/player/notifications'));
    expect(res.status).toBe(403);
  });

  it('signed out: 401, nothing marked', async () => {
    const res = await notificationsPOST(jsonReq('http://x/api/player/notifications'));
    expect(res.status).toBe(401);
  });

  it('mark-read clears the unread count and reports the flipped rows', async () => {
    sessionValue = { username: 'amy' };
    unreadCount = 3;
    markedRead = 3;
    const res = await notificationsPOST(jsonReq('http://x/api/player/notifications'));
    expect(res.status).toBe(200);
    expect(await res.json()).toEqual({ markedRead: 3 });
    expect(unreadCount).toBe(0);
  });
});

// -- POST /api/games/[word]/favorite (favorite event → notification row) ------

describe('POST /api/games/[word]/favorite', () => {
  it('cross-origin request is blocked', async () => {
    sameOrigin = false;
    const res = await favoritePOST(jsonReq('http://x/api/games/bakery/favorite'), {
      params: Promise.resolve({ word: 'bakery' }),
    });
    expect(res.status).toBe(403);
  });

  it('signed out: 401, no row', async () => {
    const res = await favoritePOST(jsonReq('http://x/api/games/bakery/favorite'), {
      params: Promise.resolve({ word: 'bakery' }),
    });
    expect(res.status).toBe(401);
    expect(favoriteInserts).toHaveLength(0);
  });

  it('a favorite creates one notification row addressed to the creator account', async () => {
    sessionValue = { username: 'ben' };
    const res = await favoritePOST(jsonReq('http://x/api/games/bakery/favorite'), {
      params: Promise.resolve({ word: 'bakery' }),
    });
    expect(res.status).toBe(201);
    expect(await res.json()).toEqual({ delivered: true });
    expect(favoriteInserts).toHaveLength(1);
    const [accountId, type, payload] = favoriteInserts[0].params as [string, string, string];
    expect(accountId).toBe('u-amy');
    expect(type).toBe('favorite');
    expect(JSON.parse(payload)).toEqual({ actor: 'ben', game: 'bakery', title: 'Poko Bakery' });
  });

  it('a creator with no account row gets no fabricated notification', async () => {
    sessionValue = { username: 'ben' };
    creatorRows = [];
    const res = await favoritePOST(jsonReq('http://x/api/games/bakery/favorite'), {
      params: Promise.resolve({ word: 'bakery' }),
    });
    expect(res.status).toBe(201);
    expect(await res.json()).toEqual({ delivered: false });
    expect(favoriteInserts).toHaveLength(0);
  });

  it('favoriting your own game is not a social event', async () => {
    sessionValue = { username: 'Amy' };
    const res = await favoritePOST(jsonReq('http://x/api/games/bakery/favorite'), {
      params: Promise.resolve({ word: 'bakery' }),
    });
    expect(res.status).toBe(200);
    expect(await res.json()).toEqual({ delivered: false });
    expect(favoriteInserts).toHaveLength(0);
  });

  it('an unknown game is a 404 with zero writes', async () => {
    sessionValue = { username: 'ben' };
    const res = await favoritePOST(jsonReq('http://x/api/games/nowhere/favorite'), {
      params: Promise.resolve({ word: 'nowhere' }),
    });
    expect(res.status).toBe(404);
    expect(favoriteInserts).toHaveLength(0);
  });
});

// -- friend event (social route → notification store) -------------------------

describe('friend event emission via /api/player/social', () => {
  it('a successful friend add records one friend notification for the target', async () => {
    const { POST: socialPOST } = await import('@/app/api/player/social/route');
    const { recordNotification } = await import('@/lib/server/notification-store');
    sessionValue = { username: 'ben' };
    const res = await socialPOST(jsonReq('http://x/api/player/social', { action: 'add', username: 'amy' }));
    expect(res.status).toBe(200);
    expect(recordNotification).toHaveBeenCalledWith({
      recipientUsername: 'amy',
      type: 'friend',
      payload: { actor: 'ben' },
    });
  });

  it('a re-add (exists) emits nothing', async () => {
    const socialRoute = await import('@/app/api/player/social/route');
    const { recordNotification } = await import('@/lib/server/notification-store');
    addFriendResult = 'exists';
    sessionValue = { username: 'ben' };
    await socialRoute.POST(jsonReq('http://x/api/player/social', { action: 'add', username: 'amy' }));
    expect(recordNotification).not.toHaveBeenCalled();
  });
});
