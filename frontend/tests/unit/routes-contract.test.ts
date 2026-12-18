// OD-6 D2 — Route contract tests. The six handlers are exercised with the
// session/CSRF/store boundaries mocked, and every response is asserted
// against the exact JSON shape (field names, status codes, error strings)
// the cookie era produced — the byte-compatibility guarantee of the spec.
import { beforeEach, describe, expect, it, vi } from 'vitest';
import { sanitizeAvatarColors } from '@/lib/player/avatar';

// -- Boundary mocks ----------------------------------------------------------

let sessionValue: { username: string } | null = null;

vi.mock('@/lib/auth/session', () => ({
  getServerSession: async () => sessionValue,
  createSessionToken: (username: string) => `tok.${username}`, // shape irrelevant; cookie mechanics tested in D1-era unit suite
  SESSION_COOKIE_NAME: 'pokox_session',
}));

vi.mock('@/lib/security/csrf', () => ({
  isSameOriginRequest: vi.fn(() => sameOrigin),
}));

let sameOrigin = true;

vi.mock('@/lib/server/store', () => ({
  ensureAccount: vi.fn(async () => ({ userId: 'u-1', firebaseUid: 'portal:amy', username: 'amy' })),
  readWallet: vi.fn(async () => ({
    balance: 175,
    transactions: [{ id: 't1', label: 'Store: Red Hat', delta: -75, at: '2026-12-17T00:00:00.000Z' }],
  })),
  writeWallet: vi.fn(async () => undefined),
  readAvatarColors: vi.fn(async () => ({ head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' })),
  writeAvatarColors: vi.fn(async (_u: string, c: unknown) => sanitizeAvatarColors(c as never)),
  readInventory: vi.fn(async () => ({ ownedIds: ['studio-hoodie'], equippedIds: ['studio-hoodie'] })),
  writeInventory: vi.fn(async () => undefined),
  purchaseItem: vi.fn(async (...args: unknown[]) => purchaseOutcome(...(args as [string, string, string, number, boolean]))),
  listFriends: vi.fn(async () => listedFriends),
  addFriend: vi.fn(async () => addFriendResult),
  removeFriend: vi.fn(async () => true),
}));

vi.mock('@/lib/server/account-link', () => ({
  resolveVerifiedAccount: vi.fn(async () => ({ userId: 'u-1', firebaseUid: 'fb-amy', username: 'amy' })),
}));

// OD-8 D2: the verifier is mocked; tests drive the accepted path and every
// rejection code through the route's real mapping.
let verifyResult: unknown = null;
vi.mock('@/lib/server/firebase-verify', () => {
  class FirebaseVerificationError extends Error {
    constructor(public readonly code: string) {
      super(code);
    }
  }
  return {
    FirebaseVerificationError,
    verifyFirebaseIdToken: vi.fn(async () => {
      if (verifyResult === 'unavailable') throw new Error('FIREBASE_PROJECT_ID is not set');
      if (verifyResult instanceof Error) throw verifyResult;
      return verifyResult;
    }),
  };
});

let purchaseOutcome: (...args: unknown[]) => Promise<{ ok: boolean; error?: string }> = async () => ({ ok: true });
let listedFriends: unknown[] = [];
let addFriendResult: 'added' | 'exists' | 'self' = 'added';

import { GET as authGET, POST as authPOST } from '@/app/api/auth/session/route';
import { GET as walletGET } from '@/app/api/player/wallet/route';
import { GET as avatarGET, POST as avatarPOST } from '@/app/api/player/avatar/route';
import { GET as invGET, POST as invPOST } from '@/app/api/player/inventory/route';
import { GET as socialGET, POST as socialPOST } from '@/app/api/player/social/route';
import { FirebaseVerificationError } from '@/lib/server/firebase-verify';

function jsonReq(url: string, body: unknown, init: RequestInit = {}): Request {
  return new Request(url, {
    method: 'POST',
    headers: { 'content-type': 'application/json' },
    body: JSON.stringify(body),
    ...init,
  });
}

beforeEach(() => {
  sessionValue = null;
  sameOrigin = true;
  purchaseOutcome = async () => ({ ok: true });
  listedFriends = [];
  addFriendResult = 'added';
  verifyResult = null;
});

// -- /api/auth/session -------------------------------------------------------

describe('GET /api/auth/session', () => {
  it('signed out: golden shape', async () => {
    const res = await authGET();
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({
      authenticated: false,
      user: null,
      balance: 0,
      avatarColors: { head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' },
    });
  });

  it('signed in: golden shape with store balance and avatar', async () => {
    sessionValue = { username: 'amy' };
    const res = await authGET();
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({
      authenticated: true,
      user: { username: 'amy' },
      balance: 175,
      avatarColors: { head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' },
    });
  });
});

describe('POST /api/auth/session', () => {
  it('verified token sign-in: golden shape, sets the session cookie', async () => {
    verifyResult = {
      iss: 'https://securetoken.google.com/test-project',
      aud: 'test-project',
      sub: 'fb-amy',
      exp: Math.floor(Date.now() / 1000) + 3600,
      iat: Math.floor(Date.now() / 1000),
      email: 'amy@pokox.dev',
    };
    const res = await authPOST(jsonReq('http://x/api/auth/session', { idToken: 'token.from.firebase' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ authenticated: true, user: { username: 'amy' } });
    const setCookie = res.headers.get('set-cookie') ?? '';
    expect(setCookie).toContain('pokox_session=');
    expect(setCookie).toContain('Max-Age=604800');
  });

  it('missing token: 400 with the honest error', async () => {
    const missing = await authPOST(jsonReq('http://x/api/auth/session', {}));
    expect(missing.status).toBe(400);
    await expect(missing.json()).resolves.toEqual({ error: 'Sign-in token missing.' });
  });

  it('every rejection maps to its distinct, honest error', async () => {
    const cases: Array<[Error, number, string]> = [
      [new FirebaseVerificationError('malformed-token'), 400, 'Sign-in token is malformed.'],
      [new FirebaseVerificationError('invalid-signature'), 401, 'Sign-in token failed verification.'],
      [new FirebaseVerificationError('expired-token'), 401, 'Session expired — sign in again.'],
      [new FirebaseVerificationError('invalid-audience'), 401, 'Sign-in token was not issued for this app.'],
      [new FirebaseVerificationError('invalid-issuer'), 401, 'Sign-in token was not issued for this app.'],
      [new FirebaseVerificationError('invalid-subject'), 401, 'Sign-in token has no subject.'],
    ];
    for (const [error, status, message] of cases) {
      verifyResult = error;
      const res = await authPOST(jsonReq('http://x/api/auth/session', { idToken: 'token' }));
      expect(res.status).toBe(status);
      await expect(res.json()).resolves.toEqual({ error: message });
    }
  });

  it('verifier infrastructure failure: 502, never a session', async () => {
    verifyResult = 'unavailable';
    const res = await authPOST(jsonReq('http://x/api/auth/session', { idToken: 'token' }));
    expect(res.status).toBe(502);
    await expect(res.json()).resolves.toEqual({ error: 'Identity service unavailable.' });
  });

  it('cross-origin requests stay blocked', async () => {
    sameOrigin = false;
    const csrf = await authPOST(jsonReq('http://x/api/auth/session', { idToken: 'token' }));
    sameOrigin = true;
    expect(csrf.status).toBe(403);
    await expect(csrf.json()).resolves.toEqual({ error: 'Cross-origin request blocked.' });
  });
});

// -- /api/player/wallet ------------------------------------------------------

describe('GET /api/player/wallet', () => {
  it('signed out: golden shape', async () => {
    const res = await walletGET();
    await expect(res.json()).resolves.toEqual({ authenticated: false, balance: 0, transactions: [] });
  });

  it('signed in: golden shape with ledger', async () => {
    sessionValue = { username: 'amy' };
    const res = await walletGET();
    await expect(res.json()).resolves.toEqual({
      authenticated: true,
      balance: 175,
      transactions: [{ id: 't1', label: 'Store: Red Hat', delta: -75, at: '2026-12-17T00:00:00.000Z' }],
    });
  });
});

// -- /api/player/avatar ------------------------------------------------------

describe('GET /api/player/avatar', () => {
  it('signed out: default colors, golden shape', async () => {
    const res = await avatarGET();
    await expect(res.json()).resolves.toEqual({
      colors: { head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' },
    });
  });

  it('signed in: store colors, golden shape', async () => {
    sessionValue = { username: 'amy' };
    const res = await avatarGET();
    await expect(res.json()).resolves.toEqual({
      colors: { head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' },
    });
  });
});

describe('POST /api/player/avatar', () => {
  it('saved: golden shape and status', async () => {
    sessionValue = { username: 'amy' };
    const res = await avatarPOST(jsonReq('http://x/api/player/avatar', { head: '#123456' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({
      saved: true,
      colors: { head: '#123456', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' },
    });
  });

  it('signed out: 401 with the era error string', async () => {
    const res = await avatarPOST(jsonReq('http://x/api/player/avatar', {}));
    expect(res.status).toBe(401);
    await expect(res.json()).resolves.toEqual({ error: 'Please sign in to save your avatar.' });
  });
});

// -- /api/player/inventory ---------------------------------------------------

describe('GET /api/player/inventory', () => {
  it('signed out: golden shape', async () => {
    const res = await invGET();
    await expect(res.json()).resolves.toEqual({ authenticated: false, ownedIds: [], equippedIds: [] });
  });

  it('signed in: golden shape', async () => {
    sessionValue = { username: 'amy' };
    const res = await invGET();
    await expect(res.json()).resolves.toEqual({ authenticated: true, ownedIds: ['studio-hoodie'], equippedIds: ['studio-hoodie'] });
  });
});

describe('POST /api/player/inventory', () => {
  it('acquire: golden shape (ok, ownedIds, equippedIds, balance)', async () => {
    sessionValue = { username: 'amy' };
    const res = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ ok: true, ownedIds: ['studio-hoodie'], equippedIds: ['studio-hoodie'], balance: 175 });
  });

  it('insufficient funds: 400 with the era error string', async () => {
    sessionValue = { username: 'amy' };
    purchaseOutcome = async () => ({ ok: false, error: 'insufficient' });
    const res = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
    expect(res.status).toBe(400);
    await expect(res.json()).resolves.toEqual({ error: 'Insufficient Pokoins balance.' });
  });

  it('unknown item: 404; invalid action: 400; not signed in: 401 — era strings', async () => {
    sessionValue = { username: 'amy' };
    const missing = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'nope' }));
    expect(missing.status).toBe(404);
    await expect(missing.json()).resolves.toEqual({ error: 'Item not found.' });

    const badAction = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'transmogrify', itemId: 'studio-hoodie' }));
    expect(badAction.status).toBe(400);
    await expect(badAction.json()).resolves.toEqual({ error: 'Invalid action.' });

    sessionValue = null;
    const signedOut = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
    expect(signedOut.status).toBe(401);
    await expect(signedOut.json()).resolves.toEqual({ error: 'Please sign in first.' });
  });
});

// -- /api/player/social ------------------------------------------------------

describe('GET /api/player/social', () => {
  it('signed out: golden shape', async () => {
    const res = await socialGET();
    await expect(res.json()).resolves.toEqual({ authenticated: false, friends: [] });
  });

  it('signed in: friends list (portal and host edges both resolved by the store)', async () => {
    sessionValue = { username: 'amy' };
    listedFriends = [
      { username: 'Ben', status: 'online' },
      { username: 'HostPal', status: 'offline' }, // source='host' edge, resolved identically
    ];
    const res = await socialGET();
    await expect(res.json()).resolves.toEqual({
      authenticated: true,
      friends: [
        { username: 'Ben', status: 'online' },
        { username: 'HostPal', status: 'offline' },
      ],
    });
  });
});

describe('POST /api/player/social', () => {
  it('add: golden shape returns the updated list', async () => {
    sessionValue = { username: 'amy' };
    listedFriends = [{ username: 'ben', status: 'online' }];
    const res = await socialPOST(jsonReq('http://x/api/player/social', { action: 'add', username: 'ben' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ friends: [{ username: 'ben', status: 'online' }] });
  });

  it('self-add and bad length: 400 with era strings; invalid action: 400', async () => {
    sessionValue = { username: 'amy' };
    addFriendResult = 'self';
    const self = await socialPOST(jsonReq('http://x/api/player/social', { action: 'add', username: 'amy' }));
    expect(self.status).toBe(400);
    await expect(self.json()).resolves.toEqual({ error: 'Cannot add yourself.' });

    const short = await socialPOST(jsonReq('http://x/api/player/social', { action: 'add', username: 'ab' }));
    expect(short.status).toBe(400);
    await expect(short.json()).resolves.toEqual({ error: 'Username must be 3–32 characters.' });

    const badAction = await socialPOST(jsonReq('http://x/api/player/social', { action: 'poke', username: 'ben' }));
    expect(badAction.status).toBe(400);
    await expect(badAction.json()).resolves.toEqual({ error: 'Invalid action.' });
  });

  it('remove: golden shape returns the updated list', async () => {
    sessionValue = { username: 'amy' };
    listedFriends = [{ username: 'PokoBuilder', status: 'playing', gameWord: 'bakery', gameTitle: 'Poko Bakery' }];
    const res = await socialPOST(jsonReq('http://x/api/player/social', { action: 'remove', username: 'ben' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({
      friends: [{ username: 'PokoBuilder', status: 'playing', gameWord: 'bakery', gameTitle: 'Poko Bakery' }],
    });
  });
});
