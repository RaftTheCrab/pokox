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
  readAvatarColors: vi.fn(async () => ({ head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' })),
  writeAvatarColors: vi.fn(async (_u: string, c: unknown) => sanitizeAvatarColors(c as never)),
  readInventory: vi.fn(async () => ({ ownedIds: ['studio-hoodie'], equippedIds: ['studio-hoodie'] })),
  writeInventory: vi.fn(async () => undefined),
  purchaseItem: vi.fn(async (...args: unknown[]) => purchaseOutcome(...(args as [string, string, boolean, string?]))),
  listFriends: vi.fn(async () => listedFriends),
  listFriendRequests: vi.fn(async () => ({ incoming: [], outgoing: [] })),
  addFriend: vi.fn(async () => addFriendResult),
  acceptFriendRequest: vi.fn(async () => true),
  declineFriendRequest: vi.fn(async () => true),
  cancelFriendRequest: vi.fn(async () => true),
  removeFriend: vi.fn(async () => true),
  searchPlayers: vi.fn(async () => []),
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
let addFriendResult: 'pending' | 'accepted' | 'exists' | 'self' | 'not_found' | 'limit' = 'pending';

// OD-1 D2: chat store boundary mocked; the rate limiter runs for real against
// its in-memory window (reset per test), and the moderation sink records its
// calls for the emit-on-threshold assertions.
let chatHistoryRows: unknown[] = [];
let writeChatBehavior: (...args: unknown[]) => Promise<void> = async () => undefined;
vi.mock('@/lib/server/chat-store', () => {
  class ChatMessageValidationError extends Error {}
  return {
    ChatMessageValidationError,
    readChatHistory: vi.fn(async () => chatHistoryRows),
    writeChatMessage: vi.fn(async (...args: unknown[]) =>
      writeChatBehavior(...(args as [string, string, string | null, string])),
    ),
  };
});

vi.mock('@/lib/server/moderation-store', () => ({
  recordModerationEvent: vi.fn(async () => undefined),
  reasonCodeFor: (category: string) => `MOD_${category.toUpperCase()}`,
}));

// OD-1 D1: the feedback store boundary is mocked; the route's guard order
// (CSRF → rate limit → session → validation) runs for real.
let setFeedbackBehavior: (...args: unknown[]) => Promise<{ voted: number | null; likePct: number | null }> =
  async () => ({ voted: 1, likePct: 100 });
vi.mock('@/lib/server/feedback-store', () => ({
  setGameFeedback: vi.fn(async (...args: unknown[]) => setFeedbackBehavior(...(args as [string, string, number]))),
  readLikePcts: vi.fn(async () => new Map()),
  computeLikePct: (likes: number, dislikes: number) =>
    likes + dislikes === 0 ? null : Math.round((likes / (likes + dislikes)) * 100),
}));

// OD-4 D4: the report store boundary is mocked; the route's evidence
// resolution (control-plane manifest fetch) runs for real against a stubbed
// global fetch.
let fileReportBehavior: (...args: unknown[]) => Promise<{ caseId: string; deduped: boolean }> = async () => ({
  caseId: '77',
  deduped: false,
});
vi.mock('@/lib/server/report-store', () => {
  class ReportValidationError extends Error {}
  class ReportStoreUnavailableError extends Error {}
  return {
    ReportValidationError,
    ReportStoreUnavailableError,
    fileReport: vi.fn(async (...args: unknown[]) => fileReportBehavior(...(args as [never]))),
  };
});

import { GET as authGET, POST as authPOST } from '@/app/api/auth/session/route';
import { GET as walletGET } from '@/app/api/player/wallet/route';
import { GET as avatarGET, POST as avatarPOST } from '@/app/api/player/avatar/route';
import { GET as invGET, POST as invPOST } from '@/app/api/player/inventory/route';
import { GET as socialGET, POST as socialPOST } from '@/app/api/player/social/route';
import { GET as chatGET, POST as chatPOST } from '@/app/api/games/[word]/chat/route';
import { POST as reportPOST } from '@/app/api/games/[word]/report/route';
import { POST as feedbackPOST } from '@/app/api/games/[word]/feedback/route';
import { writeChatMessage } from '@/lib/server/chat-store';
import { purchaseItem } from '@/lib/server/store';
import { recordModerationEvent } from '@/lib/server/moderation-store';
import { fileReport } from '@/lib/server/report-store';
import { RATE_LIMIT_TIERS, resetRateLimitsForTests } from '@/lib/security/rate-limit';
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
  addFriendResult = 'pending';
  verifyResult = null;
  chatHistoryRows = [];
  writeChatBehavior = async () => undefined;
  fileReportBehavior = async () => ({ caseId: '77', deduped: false });
  setFeedbackBehavior = async () => ({ voted: 1, likePct: 100 });
  resetRateLimitsForTests();
  // Clear accumulated mock call history; the implementations set in the
  // factories are kept.
  vi.clearAllMocks();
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
      [new FirebaseVerificationError('expired-token'), 401, 'Session expired. Sign in again.'],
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

  it('ledger refusals map to status codes: already-owned 409, non-cosmetic 400', async () => {
    sessionValue = { username: 'amy' };
    purchaseOutcome = async () => ({ ok: false, error: 'already_owned' });
    const owned = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
    expect(owned.status).toBe(409);
    await expect(owned.json()).resolves.toEqual({ error: 'You already own this item.' });

    purchaseOutcome = async () => ({ ok: false, error: 'not_cosmetic' });
    const model = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
    expect(model.status).toBe(400);
    await expect(model.json()).resolves.toEqual({ error: 'Only cosmetics can be purchased.' });
  });

  it('acquire passes the client orderId through for idempotent retries', async () => {
    sessionValue = { username: 'amy' };
    await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie', orderId: 'ord-42' }));
    expect(vi.mocked(purchaseItem)).toHaveBeenCalledWith('amy', 'studio-hoodie', true, 'ord-42');
  });

  // P6 D5 (wave row 10 / P2-5): the orderId becomes the ledger's idem key —
  // a 10 KB string is junk-key bloat, and it must be REFUSED (400), not
  // silently dropped: a silent drop would break the retry-idempotency the
  // field exists for.
  it('refuses an over-long orderId with 400 before any purchase', async () => {
    sessionValue = { username: 'amy' };
    const res = await invPOST(jsonReq('http://x/api/player/inventory', {
      action: 'acquire',
      itemId: 'studio-hoodie',
      orderId: 'o'.repeat(10_000),
    }));
    expect(res.status).toBe(400);
    await expect(res.json()).resolves.toEqual({ error: 'orderId is too long.' });
    expect(vi.mocked(purchaseItem)).not.toHaveBeenCalled();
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
    await expect(res.json()).resolves.toEqual({
      authenticated: false,
      friends: [],
      incomingRequests: [],
      outgoingRequests: [],
      results: [],
    });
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
        { username: 'Ben', status: 'online', badges: [] },
        { username: 'HostPal', status: 'offline', badges: [] },
      ],
      incomingRequests: [],
      outgoingRequests: [],
    });
  });
});

describe('POST /api/player/social', () => {
  it('add: sends pending request and returns updated social payload', async () => {
    sessionValue = { username: 'amy' };
    listedFriends = [{ username: 'ben', status: 'online' }];
    const res = await socialPOST(jsonReq('http://x/api/player/social', { action: 'add', username: 'ben' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({
      authenticated: true,
      friends: [{ username: 'ben', status: 'online', badges: [] }],
      incomingRequests: [],
      outgoingRequests: [],
      status: 'pending',
    });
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

  it('remove: returns updated social payload', async () => {
    sessionValue = { username: 'amy' };
    listedFriends = [{ username: 'Ben', status: 'playing', gameWord: 'bakery', gameTitle: 'Poko Bakery' }];
    const res = await socialPOST(jsonReq('http://x/api/player/social', { action: 'remove', username: 'ben' }));
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({
      authenticated: true,
      friends: [{ username: 'Ben', status: 'playing', gameWord: 'bakery', gameTitle: 'Poko Bakery', badges: [] }],
      incomingRequests: [],
      outgoingRequests: [],
      status: 'removed',
    });
  });
});

// -- /api/games/[word]/chat (OD-1 D2: CSRF, chat tier, moderation hook) ------

const chatContext = { params: Promise.resolve({ word: 'bakery' }) };

function chatReq(body: unknown): Request {
  return jsonReq('http://x/api/games/bakery/chat', body);
}

describe('GET /api/games/[word]/chat', () => {
  it('signed out: returns 401 before reading chat history', async () => {
    sessionValue = null;
    const res = await chatGET(new Request('http://x/api/games/bakery/chat'), chatContext);
    expect(res.status).toBe(401);
  });

  it('returns the history under the same message shape when signed in', async () => {
    sessionValue = { username: 'amy' };
    chatHistoryRows = [
      { id: '1', authorUid: 'u-1', authorUsername: 'amy', body: 'hi', createdAt: '2026-12-18T00:00:00.000Z' },
    ];
    const res = await chatGET(new Request('http://x/api/games/bakery/chat'), chatContext);
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ messages: chatHistoryRows });
  });

  it('default tier: past the generous read limit, 429 and the Postgres read is skipped', async () => {
    sessionValue = { username: 'amy' };
    for (let i = 0; i < RATE_LIMIT_TIERS.default.limit; i++) {
      const res = await chatGET(new Request('http://x/api/games/bakery/chat'), chatContext);
      expect(res.status).toBe(200);
    }
    const reads = vi.mocked(await import('@/lib/server/chat-store')).readChatHistory;
    const readsBefore = (reads as ReturnType<typeof vi.fn>).mock.calls.length;
    const blocked = await chatGET(new Request('http://x/api/games/bakery/chat'), chatContext);
    expect(blocked.status).toBe(429);
    expect(blocked.headers.get('retry-after')).toBeTruthy();
    await expect(blocked.json()).resolves.toEqual({
      error: 'Too many requests. Slow down and retry shortly.',
    });
    expect((reads as ReturnType<typeof vi.fn>).mock.calls.length).toBe(readsBefore);
  });
});

describe('POST /api/games/[word]/chat', () => {
  it('signed in: persists with session-attributed authorship (never client body.uid)', async () => {
    sessionValue = { username: 'amy' };
    const res = await chatPOST(chatReq({ uid: 'spoofed-uid', text: 'hello' }), chatContext);
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ persisted: true });
    expect(vi.mocked(writeChatMessage)).toHaveBeenCalledWith('bakery', 'amy', 'amy', 'hello');
  });

  it('cross-origin requests stay blocked (the CSRF gap every other mutating route already closed)', async () => {
    sessionValue = { username: 'amy' };
    sameOrigin = false;
    const res = await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
    expect(res.status).toBe(403);
    await expect(res.json()).resolves.toEqual({ error: 'Cross-origin request blocked.' });
    expect(vi.mocked(writeChatMessage)).not.toHaveBeenCalled();
  });

  it('signed out: 401 before any store call', async () => {
    const res = await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
    expect(res.status).toBe(401);
    await expect(res.json()).resolves.toEqual({ error: 'Sign in to chat' });
    expect(vi.mocked(writeChatMessage)).not.toHaveBeenCalled();
  });

  it('chat tier: bursting past the limit returns 429 + Retry-After and the store is not called again', async () => {
    sessionValue = { username: 'amy' };
    for (let i = 0; i < RATE_LIMIT_TIERS.chat.limit; i++) {
      const res = await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
      expect(res.status).toBe(200);
    }
    const writes = vi.mocked(writeChatMessage);
    const writesBefore = writes.mock.calls.length;
    const blocked = await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
    expect(blocked.status).toBe(429);
    expect(blocked.headers.get('retry-after')).toBeTruthy();
    await expect(blocked.json()).resolves.toEqual({
      error: 'Too many requests. Slow down and retry shortly.',
    });
    expect(writes.mock.calls.length).toBe(writesBefore);
  });

  it('window expiry with a mocked clock: the sender is admitted again after the window', async () => {
    vi.useFakeTimers();
    try {
      vi.setSystemTime(1_766_000_000_000);
      sessionValue = { username: 'amy' };
      for (let i = 0; i < RATE_LIMIT_TIERS.chat.limit; i++) {
        await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
      }
      expect((await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext)).status).toBe(429);
      vi.setSystemTime(1_766_000_000_000 + 61_000);
      const again = await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
      expect(again.status).toBe(200);
    } finally {
      vi.useRealTimers();
    }
  });

  it('moderation hook: one append-only event on the threshold trip, none on later blocks, no moderator identity', async () => {
    sessionValue = { username: 'amy' };
    for (let i = 0; i < RATE_LIMIT_TIERS.chat.limit; i++) {
      await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
    }
    await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext); // the trip
    await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext); // blocked again: no new event
    const mock = vi.mocked(recordModerationEvent);
    expect(mock).toHaveBeenCalledTimes(1);
    // The exact D3 shape: source, game word, suspect ids, evidence reference,
    // category, and the derived reason code — and nothing else (a toEqual
    // against this object fails if a moderator identity field ever appears).
    expect(mock.mock.calls[0][0]).toEqual({
      source: 'portal_chat_flood',
      gameWord: 'bakery',
      suspectUids: [],
      suspectUsernames: ['amy'],
      evidenceRowId: null,
      category: 'spam',
    });
  });

  it('moderation hook: a valid burst under the limit emits nothing', async () => {
    sessionValue = { username: 'amy' };
    await chatPOST(chatReq({ uid: 'u-1', text: 'hello' }), chatContext);
    expect(vi.mocked(recordModerationEvent)).not.toHaveBeenCalled();
  });
});

// -- OD-4 D4: POST /api/games/[word]/report -----------------------------------

const reportContext = { params: Promise.resolve({ word: 'bakery' }) };

function reportReq(body: unknown): Request {
  return jsonReq('http://x/api/games/bakery/report', body);
}

describe('POST /api/games/[word]/report', () => {
  it('signed in, chat evidence: 201 golden shape, files one case attributed to the session', async () => {
    sessionValue = { username: 'amy' };
    const res = await reportPOST(reportReq({ kind: 'chat', message_id: '42', note: 'spamming the lobby' }), reportContext);
    expect(res.status).toBe(201);
    await expect(res.json()).resolves.toEqual({ reported: true, case_id: '77', deduped: false });
    expect(vi.mocked(fileReport)).toHaveBeenCalledWith({
      gameWord: 'bakery',
      reportedBy: 'amy',
      evidence: { kind: 'chat', evidenceRowId: '42' },
      note: 'spamming the lobby',
    });
  });

  it('duplicate report: the dedupe decision is the store\'s, surfaced as 200 with the original case id', async () => {
    sessionValue = { username: 'amy' };
    fileReportBehavior = async () => ({ caseId: '77', deduped: true });
    const res = await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext);
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ reported: true, case_id: '77', deduped: true });
  });

  it('scene evidence: the route resolves the manifest CID from the control plane, never the client', async () => {
    sessionValue = { username: 'amy' };
    vi.stubEnv('POKOX_CONTROL_URL', 'http://control.test');
    vi.stubEnv('POKO_TICKET_SECRET', 'contract-test-secret');
    const fetchMock = vi.fn(async (url: unknown, init?: unknown) => ({
      ok: true,
      status: 200,
      json: async () => ({ manifest_cid: 'a'.repeat(64) }),
      url: String(url),
    }));
    vi.stubGlobal('fetch', fetchMock);
    try {
      const res = await reportPOST(reportReq({ kind: 'scene' }), reportContext);
      expect(res.status).toBe(201);
      expect(vi.mocked(fileReport)).toHaveBeenCalledWith(
        expect.objectContaining({ evidence: { kind: 'scene', manifestCid: 'a'.repeat(64) } }),
      );
      // The resolution is a portal forward: service token on the manifest read.
      const headers = (fetchMock.mock.calls[0][1] as { headers: Record<string, string> }).headers;
      expect(headers['x-pokox-service-token']).toBeTruthy();
    } finally {
      vi.unstubAllGlobals();
      vi.unstubAllEnvs();
    }
  });

  it('scene evidence: an unknown game 404s before any store call', async () => {
    sessionValue = { username: 'amy' };
    vi.stubEnv('POKOX_CONTROL_URL', 'http://control.test');
    const fetchMock = vi.fn(async () => ({ ok: false, status: 404, json: async () => ({}) }));
    vi.stubGlobal('fetch', fetchMock);
    try {
      const res = await reportPOST(reportReq({ kind: 'scene' }), reportContext);
      expect(res.status).toBe(404);
      await expect(res.json()).resolves.toEqual({ error: 'Game not found in catalog.' });
      expect(vi.mocked(fileReport)).not.toHaveBeenCalled();
    } finally {
      vi.unstubAllGlobals();
      vi.unstubAllEnvs();
    }
  });

  it('every rejection is distinct and honest, and none reaches the store', async () => {
    const res401 = await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext);
    expect(res401.status).toBe(401);
    await expect(res401.json()).resolves.toEqual({ error: 'Please sign in first.' });

    sessionValue = { username: 'amy' };

    sameOrigin = false;
    const csrf = await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext);
    sameOrigin = true;
    expect(csrf.status).toBe(403);
    await expect(csrf.json()).resolves.toEqual({ error: 'Cross-origin request blocked.' });

    const badKind = await reportPOST(reportReq({ kind: 'poem' }), reportContext);
    expect(badKind.status).toBe(400);
    await expect(badKind.json()).resolves.toEqual({ error: 'kind must be "chat" or "scene".' });

    const noMessage = await reportPOST(reportReq({ kind: 'chat' }), reportContext);
    expect(noMessage.status).toBe(400);
    await expect(noMessage.json()).resolves.toEqual({ error: 'message_id is required to report a chat message.' });

    // The route maps the real error classes from the store module.
    const { ReportValidationError } = await import('@/lib/server/report-store');
    fileReportBehavior = async () => {
      throw new ReportValidationError('Reported chat message not found');
    };
    const badEvidence = await reportPOST(reportReq({ kind: 'chat', message_id: '99999' }), reportContext);
    expect(badEvidence.status).toBe(400);
    await expect(badEvidence.json()).resolves.toEqual({ error: 'Reported chat message not found' });

    const { ReportStoreUnavailableError } = await import('@/lib/server/report-store');
    fileReportBehavior = async () => {
      throw new ReportStoreUnavailableError('cases table is missing');
    };
    const unavailable = await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext);
    expect(unavailable.status).toBe(502);
    await expect(unavailable.json()).resolves.toEqual({ error: 'Report store unavailable.' });

    expect(vi.mocked(fileReport)).toHaveBeenCalled();
  });

  it('match tier: a flood returns 429 + Retry-After, costs zero report writes, and emits one emit-once event', async () => {
    sessionValue = { username: 'amy' };
    for (let i = 0; i < RATE_LIMIT_TIERS.match.limit; i++) {
      const res = await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext);
      expect(res.status).toBe(201);
    }
    const reports = vi.mocked(fileReport);
    const reportsBefore = reports.mock.calls.length;
    const blocked = await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext);
    expect(blocked.status).toBe(429);
    expect(blocked.headers.get('retry-after')).toBeTruthy();
    await expect(blocked.json()).resolves.toEqual({ error: 'Too many requests. Slow down and retry shortly.' });
    expect(reports.mock.calls.length).toBe(reportsBefore);

    await reportPOST(reportReq({ kind: 'chat', message_id: '42' }), reportContext); // still blocked
    const mock = vi.mocked(recordModerationEvent);
    expect(mock).toHaveBeenCalledTimes(1);
    // Emit-once flood event — same shape discipline as the chat hook: no
    // moderator identity, evidence null (nothing was stored on the block).
    expect(mock.mock.calls[0][0]).toEqual({
      source: 'portal_report_flood',
      gameWord: 'bakery',
      suspectUids: [],
      suspectUsernames: ['amy'],
      evidenceRowId: null,
      category: 'spam',
    });
  });
});

// -- OD-1 D2: burst pinning on the other tiered POST routes ------------------

describe('POST /api/player/inventory rate limit', () => {
  it('economy tier: bursting past the limit returns 429 and the purchase store is not called', async () => {
    sessionValue = { username: 'amy' };
    for (let i = 0; i < RATE_LIMIT_TIERS.economy.limit; i++) {
      const res = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
      expect(res.status).toBe(200);
    }
    const purchases = vi.mocked(await import('@/lib/server/store')).purchaseItem;
    const purchasesBefore = (purchases as ReturnType<typeof vi.fn>).mock.calls.length;
    const blocked = await invPOST(jsonReq('http://x/api/player/inventory', { action: 'acquire', itemId: 'studio-hoodie' }));
    expect(blocked.status).toBe(429);
    expect(blocked.headers.get('retry-after')).toBeTruthy();
    await expect(blocked.json()).resolves.toEqual({
      error: 'Too many requests. Slow down and retry shortly.',
    });
    expect((purchases as ReturnType<typeof vi.fn>).mock.calls.length).toBe(purchasesBefore);
  });
});

describe('POST /api/auth/session rate limit', () => {
  it('auth tier: bursting past 10 sign-in attempts per IP returns 429 before verification or account resolution', async () => {
    verifyResult = {
      iss: 'https://securetoken.google.com/test-project',
      aud: 'test-project',
      sub: 'fb-amy',
      exp: Math.floor(Date.now() / 1000) + 3600,
      iat: Math.floor(Date.now() / 1000),
      email: 'amy@pokox.dev',
    };
    for (let i = 0; i < RATE_LIMIT_TIERS.auth.limit; i++) {
      const res = await authPOST(jsonReq('http://x/api/auth/session', { idToken: 'token' }));
      expect(res.status).toBe(200);
    }
    const resolutions = vi.mocked(await import('@/lib/server/account-link')).resolveVerifiedAccount;
    const resolutionsBefore = (resolutions as ReturnType<typeof vi.fn>).mock.calls.length;
    const blocked = await authPOST(jsonReq('http://x/api/auth/session', { idToken: 'token' }));
    expect(blocked.status).toBe(429);
    expect(blocked.headers.get('retry-after')).toBeTruthy();
    await expect(blocked.json()).resolves.toEqual({
      error: 'Too many requests. Slow down and retry shortly.',
    });
    expect((resolutions as ReturnType<typeof vi.fn>).mock.calls.length).toBe(resolutionsBefore);
  });
});

// -- OD-1 D1: the like-% vote route ------------------------------------------

function feedbackReq(body: unknown): Request {
  return jsonReq('http://x/api/games/bakery/feedback', body);
}

const feedbackContext = { params: Promise.resolve({ word: 'bakery' }) };

describe('POST /api/games/[word]/feedback', () => {
  it('signed out: 401 with the honest error, zero store writes', async () => {
    const res = await feedbackPOST(feedbackReq({ value: 1 }), feedbackContext);
    expect(res.status).toBe(401);
    await expect(res.json()).resolves.toEqual({ error: 'Please sign in first.' });
    expect(vi.mocked((await import('@/lib/server/feedback-store')).setGameFeedback)).not.toHaveBeenCalled();
  });

  it('signed in: 200 golden shape { voted, likePct } and the vote reaches the store with the account id', async () => {
    sessionValue = { username: 'amy' };
    const res = await feedbackPOST(feedbackReq({ value: 1 }), feedbackContext);
    expect(res.status).toBe(200);
    await expect(res.json()).resolves.toEqual({ voted: 1, likePct: 100 });
    const { setGameFeedback } = await import('@/lib/server/feedback-store');
    expect(vi.mocked(setGameFeedback)).toHaveBeenCalledWith('bakery', 'u-1', 1);
  });

  it('double-vote: the flip-on-double-vote rule returns 200 both times, never an error', async () => {
    sessionValue = { username: 'amy' };
    const first = await feedbackPOST(feedbackReq({ value: 1 }), feedbackContext);
    expect(first.status).toBe(200);
    await expect(first.json()).resolves.toEqual({ voted: 1, likePct: 100 });
    // The store toggles the same-value vote off; the route just relays it.
    setFeedbackBehavior = async () => ({ voted: null, likePct: 50 });
    const second = await feedbackPOST(feedbackReq({ value: 1 }), feedbackContext);
    expect(second.status).toBe(200);
    await expect(second.json()).resolves.toEqual({ voted: null, likePct: 50 });
  });

  it('malformed and non ±1 values: 400 before any store call', async () => {
    sessionValue = { username: 'amy' };
    for (const body of [{ value: 0 }, { value: 2 }, {}, { value: 'like' }]) {
      const res = await feedbackPOST(feedbackReq(body), feedbackContext);
      expect(res.status).toBe(400);
    }
    const malformed = new Request('http://x/api/games/bakery/feedback', {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: 'not json',
    });
    const res = await feedbackPOST(malformed, feedbackContext);
    expect(res.status).toBe(400);
    const { setGameFeedback } = await import('@/lib/server/feedback-store');
    expect(vi.mocked(setGameFeedback)).not.toHaveBeenCalled();
  });

  it('store failure: honest 502, no vote reported', async () => {
    sessionValue = { username: 'amy' };
    setFeedbackBehavior = async () => {
      throw new Error('POKOX_PG_URI is not set');
    };
    const res = await feedbackPOST(feedbackReq({ value: 1 }), feedbackContext);
    expect(res.status).toBe(502);
    await expect(res.json()).resolves.toEqual({ error: 'Feedback store unavailable.' });
  });

  it('cross-origin: 403 like every mutating route', async () => {
    sameOrigin = false;
    sessionValue = { username: 'amy' };
    const res = await feedbackPOST(feedbackReq({ value: 1 }), feedbackContext);
    expect(res.status).toBe(403);
    await expect(res.json()).resolves.toEqual({ error: 'Cross-origin request blocked.' });
  });
});
