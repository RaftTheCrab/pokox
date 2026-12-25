import { beforeEach, describe, expect, it, vi } from 'vitest';
import { DEFAULT_AVATAR } from '@/lib/player/avatar';
import { resetRateLimitsForTests } from '@/lib/security/rate-limit';

let sessionValue: { username: string } | null = null;
let sameOrigin = true;
const cookieJar = new Map<string, string>();

vi.mock('next/headers', () => ({
  cookies: async () => ({
    get: (name: string) => {
      const value = cookieJar.get(name);
      return value !== undefined ? { name, value } : undefined;
    },
  }),
}));

vi.mock('@/lib/auth/session', () => ({
  getServerSession: async () => sessionValue,
}));

vi.mock('@/lib/security/csrf', () => ({
  isSameOriginRequest: () => sameOrigin,
}));

vi.mock('@/lib/server/store', () => ({
  readAvatarColors: vi.fn(async () => ({
    head: '#facc15',
    torso: '#2563eb',
    arms: '#facc15',
    legs: '#1f2937',
  })),
  readInventory: vi.fn(async () => ({
    ownedIds: ['item-a', 'item-b'],
    equippedIds: ['item-a'],
  })),
  readWallet: vi.fn(async () => ({
    balance: 250,
    transactions: [],
  })),
  listFriends: vi.fn(async () => [{ username: 'bob' }]),
}));

const sampleGames = [
  { word: 'bakery', title: 'Poko Bakery', category: 'Roleplay' },
  { word: 'playground', title: 'Poko Playground', category: 'Sandbox' },
];

vi.mock('@/lib/data/catalog-server', () => ({
  fetchCatalogGames: vi.fn(async () => sampleGames),
}));

// The BFF routes switch to their Postgres stores whenever POKOX_PG_URI is set
// (the CI portal-tests job sets it). These unit tests exercise the cookie
// fallback path, so pin the pg store off and stub every store function the
// imported routes may touch — keeps the suite hermetic with or without a DSN.
vi.mock('@/lib/server/bff-pg-store', () => ({
  isPgConfigured: () => false,
  pgListFavoritesForUser: vi.fn(async () => []),
  pgSetFavorite: vi.fn(async () => []),
  pgCreateTicket: vi.fn(async () => ({
    ticket: { id: 't-pg', subject: '', category: 'bug', status: 'open', createdAt: '' },
    tickets: [],
  })),
  pgListTicketsForUser: vi.fn(async () => []),
  pgListMessagesForUser: vi.fn(async () => []),
  pgListThreadMessages: vi.fn(async () => []),
  pgAppendDirectMessage: vi.fn(async () => null),
  pgMarkThreadRead: vi.fn(async () => 0),
  pgCountUnreadForUser: vi.fn(async () => 0),
  pgListCommunities: vi.fn(async () => []),
  pgCreateCommunity: vi.fn(async () => null),
  pgSetCommunityMembership: vi.fn(async () => undefined),
}));

import { GET as profileGET } from '@/app/api/player/profile/route';
import { GET as prefsGET, POST as prefsPOST } from '@/app/api/player/preferences/route';
import { GET as favGET, POST as favPOST } from '@/app/api/player/favorites/route';
import { GET as searchGET } from '@/app/api/search/route';
import { GET as ticketsGET, POST as ticketsPOST } from '@/app/api/player/tickets/route';

function jsonPost(url: string, body: unknown): Request {
  return new Request(url, {
    method: 'POST',
    headers: { 'content-type': 'application/json', origin: 'http://localhost:3000' },
    body: JSON.stringify(body),
  });
}

describe('BFF routes (/api/player/profile, preferences, favorites, tickets, /api/search)', () => {
  beforeEach(() => {
    sessionValue = null;
    sameOrigin = true;
    cookieJar.clear();
    resetRateLimitsForTests();
  });

  it('profile GET returns guest defaults when unauthenticated', async () => {
    cookieJar.set('pokox_favorites_v1', JSON.stringify(['bakery', 'playground']));
    const res = await profileGET();
    expect(res.status).toBe(200);
    expect(res.headers.get('cache-control')).toContain('no-store');
    const json = await res.json();
    expect(json).toEqual({
      authenticated: false,
      username: null,
      colors: DEFAULT_AVATAR,
      balance: 0,
      ownedCount: 0,
      equippedIds: [],
      friendCount: 0,
      favoriteCount: 2,
    });
  });

  it('profile GET aggregates authenticated player data', async () => {
    sessionValue = { username: 'amy' };
    cookieJar.set('pokox_favorites_v1', JSON.stringify(['bakery']));
    const res = await profileGET();
    expect(res.status).toBe(200);
    const json = await res.json();
    expect(json.authenticated).toBe(true);
    expect(json.username).toBe('amy');
    expect(json.balance).toBe(250);
    expect(json.ownedCount).toBe(2);
    expect(json.equippedIds).toEqual(['item-a']);
    expect(json.friendCount).toBe(1);
    expect(json.favoriteCount).toBe(1);
  });

  it('preferences GET returns defaults and ignores corrupt cookie', async () => {
    cookieJar.set('pokox_prefs_v1', '{not-json');
    const res = await prefsGET(new Request('http://localhost:3000/api/player/preferences'));
    expect(res.status).toBe(200);
    const json = await res.json();
    expect(json.preferences).toEqual({
      theme: 'dark',
      accent: 'cobalt',
      animation: 'Poko_Idle',
      inventoryVisibility: 'everyone',
      messagePrivacy: 'friends',
      notifications: {
        friendRequests: true,
        directMessages: true,
        communityUpdates: true,
        experienceUpdates: false,
      },
      bio: '',
    });
  });

  it('preferences POST blocks cross-origin and sanitizes invalid values', async () => {
    sameOrigin = false;
    const blocked = await prefsPOST(jsonPost('http://localhost:3000/api/player/preferences', { theme: 'light' }));
    expect(blocked.status).toBe(403);

    sameOrigin = true;
    const res = await prefsPOST(
      jsonPost('http://localhost:3000/api/player/preferences', {
        theme: 'light',
        accent: 'emerald',
        animation: 'INVALID_ANIM',
      }),
    );
    expect(res.status).toBe(200);
    const json = await res.json();
    expect(json.saved).toBe(true);
    expect(json.preferences).toEqual({
      theme: 'light',
      accent: 'emerald',
      animation: 'Poko_Idle',
      inventoryVisibility: 'everyone',
      messagePrivacy: 'friends',
      notifications: {
        friendRequests: true,
        directMessages: true,
        communityUpdates: true,
        experienceUpdates: false,
      },
      bio: '',
    });
    expect(res.headers.get('set-cookie')).toContain('pokox_prefs_v1=');
  });

  it('favorites POST validates word, toggles, and respects explicit add/remove', async () => {
    const bad = await favPOST(jsonPost('http://localhost:3000/api/player/favorites', { word: '../bad!' }));
    expect(bad.status).toBe(400);

    const toggledOn = await favPOST(jsonPost('http://localhost:3000/api/player/favorites', { word: 'Bakery' }));
    expect(toggledOn.status).toBe(200);
    expect(await toggledOn.json()).toEqual({ favorited: true, favorites: ['bakery'] });

    cookieJar.set('pokox_favorites_v1', JSON.stringify(['bakery']));
    const getRes = await favGET();
    expect(await getRes.json()).toEqual({ favorites: ['bakery'] });

    const removed = await favPOST(
      jsonPost('http://localhost:3000/api/player/favorites', { word: 'bakery', action: 'remove' }),
    );
    expect(await removed.json()).toEqual({ favorited: false, favorites: [] });
  });

  it('search GET returns default scopes on empty query and caches matches', async () => {
    const empty = await searchGET(new Request('http://localhost:3000/api/search'));
    expect(empty.status).toBe(200);
    const emptyJson = await empty.json();
    expect(emptyJson.experiences).toEqual([]);
    expect(emptyJson.scopes.length).toBeGreaterThan(0);

    const first = await searchGET(new Request('http://localhost:3000/api/search?q=bakery'));
    expect(first.headers.get('x-cache')).toBe('MISS');
    const firstJson = await first.json();
    expect(firstJson.experiences).toEqual([{ word: 'bakery', title: 'Poko Bakery', category: 'Roleplay' }]);

    const second = await searchGET(new Request('http://localhost:3000/api/search?q=bakery'));
    expect(second.headers.get('x-cache')).toBe('HIT');
  });

  it('tickets GET/POST enforce auth, CSRF, and validation', async () => {
    const unauthGet = await ticketsGET();
    expect(await unauthGet.json()).toEqual({ authenticated: false, tickets: [] });

    const unauthPost = await ticketsPOST(
      jsonPost('http://localhost:3000/api/player/tickets', {
        subject: 'Help me',
        category: 'bug',
        message: 'Something broke while launching.',
      }),
    );
    expect(unauthPost.status).toBe(401);

    sessionValue = { username: 'amy' };
    const invalid = await ticketsPOST(
      jsonPost('http://localhost:3000/api/player/tickets', {
        subject: 'Hi',
        category: 'bug',
        message: 'short',
      }),
    );
    expect(invalid.status).toBe(400);

    const created = await ticketsPOST(
      jsonPost('http://localhost:3000/api/player/tickets', {
        subject: 'Launch issue',
        category: 'bug',
        contactEmail: 'amy@example.com',
        message: 'The client did not open from pokox://play/bakery.',
      }),
    );
    expect(created.status).toBe(201);
    const json = await created.json();
    expect(json.created).toBe(true);
    expect(json.ticket.status).toBe('open');
    expect(json.tickets).toHaveLength(1);
    expect(created.headers.get('set-cookie')).toContain('pokox_tickets_v1=');
  });
});
