import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { moderateText } from '@/lib/moderation/filter';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import { isPgConfigured } from '@/lib/server/bff-pg-store';
import { ensureSchema, getPool, withFreshRead } from '@/lib/server/pg';
import { getOrCreateAccount } from '@/lib/server/store';

const PREFS_COOKIE = 'pokox_prefs_v1';
const MAX_BODY_BYTES = 2048;

const VALID_THEMES = new Set(['dark', 'light']);
const VALID_ACCENTS = new Set(['cobalt', 'emerald', 'violet', 'amber']);
const VALID_ANIMATIONS = new Set(['Poko_Idle', 'Poko_Wave', 'Poko_Walk', 'Poko_Run']);
const VALID_VISIBILITY = new Set(['everyone', 'friends', 'no-one']);

export type InventoryVisibility = 'everyone' | 'friends' | 'no-one';
export type MessagePrivacy = 'everyone' | 'friends' | 'no-one';

export interface NotificationPreferences {
  friendRequests: boolean;
  directMessages: boolean;
  communityUpdates: boolean;
  experienceUpdates: boolean;
}

export interface PlayerPreferences {
  theme: 'dark' | 'light';
  accent: 'cobalt' | 'emerald' | 'violet' | 'amber';
  animation: 'Poko_Idle' | 'Poko_Wave' | 'Poko_Walk' | 'Poko_Run';
  inventoryVisibility: InventoryVisibility;
  messagePrivacy: MessagePrivacy;
  notifications: NotificationPreferences;
  bio: string;
}

const DEFAULT_PREFS: PlayerPreferences = {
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
};

function sanitizePrefs(raw: Partial<Record<string, unknown>>, fallback: PlayerPreferences): PlayerPreferences {
  const theme = typeof raw.theme === 'string' && VALID_THEMES.has(raw.theme)
    ? (raw.theme as PlayerPreferences['theme'])
    : fallback.theme;
  const accent = typeof raw.accent === 'string' && VALID_ACCENTS.has(raw.accent)
    ? (raw.accent as PlayerPreferences['accent'])
    : fallback.accent;
  const animation = typeof raw.animation === 'string' && VALID_ANIMATIONS.has(raw.animation)
    ? (raw.animation as PlayerPreferences['animation'])
    : fallback.animation;
  const inventoryVisibility = typeof raw.inventoryVisibility === 'string' && VALID_VISIBILITY.has(raw.inventoryVisibility)
    ? (raw.inventoryVisibility as InventoryVisibility)
    : fallback.inventoryVisibility;
  const messagePrivacy = typeof raw.messagePrivacy === 'string' && VALID_VISIBILITY.has(raw.messagePrivacy)
    ? (raw.messagePrivacy as MessagePrivacy)
    : fallback.messagePrivacy;
  const bio = typeof raw.bio === 'string'
    ? raw.bio.trim().slice(0, 240)
    : fallback.bio;

  const rawNotif = raw.notifications && typeof raw.notifications === 'object'
    ? (raw.notifications as Partial<Record<keyof NotificationPreferences, unknown>>)
    : {};
  const notifications: NotificationPreferences = {
    friendRequests: typeof rawNotif.friendRequests === 'boolean' ? rawNotif.friendRequests : fallback.notifications.friendRequests,
    directMessages: typeof rawNotif.directMessages === 'boolean' ? rawNotif.directMessages : fallback.notifications.directMessages,
    communityUpdates: typeof rawNotif.communityUpdates === 'boolean' ? rawNotif.communityUpdates : fallback.notifications.communityUpdates,
    experienceUpdates: typeof rawNotif.experienceUpdates === 'boolean' ? rawNotif.experienceUpdates : fallback.notifications.experienceUpdates,
  };

  return { theme, accent, animation, inventoryVisibility, messagePrivacy, notifications, bio };
}

async function readPrefsFromCookie(): Promise<PlayerPreferences> {
  try {
    const jar = await cookies();
    const raw = jar.get(PREFS_COOKIE)?.value;
    if (!raw || raw.length > MAX_BODY_BYTES) return DEFAULT_PREFS;
    const parsed = JSON.parse(raw) as Partial<Record<string, unknown>>;
    return sanitizePrefs(parsed, DEFAULT_PREFS);
  } catch {
    return DEFAULT_PREFS;
  }
}

async function pgReadPrefs(username: string): Promise<PlayerPreferences> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  return withFreshRead(async (client) => {
    const res = await client.query<{ preferences: Record<string, unknown> | null }>(
      `SELECT preferences FROM portal.pokox_player_state WHERE account_id = $1 LIMIT 1`,
      [account.userId],
    );
    return sanitizePrefs(res.rows[0]?.preferences ?? {}, DEFAULT_PREFS);
  });
}

async function pgWritePrefs(username: string, next: PlayerPreferences): Promise<PlayerPreferences> {
  await ensureSchema();
  const account = await getOrCreateAccount(username);
  const res = await getPool().query<{ preferences: Record<string, unknown> }>(
    `INSERT INTO portal.pokox_player_state (account_id, preferences, updated_at)
     VALUES ($1, $2::jsonb, now())
     ON CONFLICT (account_id) DO UPDATE
       SET preferences = COALESCE(portal.pokox_player_state.preferences, '{}'::jsonb) || $2::jsonb,
           updated_at = now()
     RETURNING preferences`,
    [account.userId, JSON.stringify(next)],
  );
  return sanitizePrefs(res.rows[0]?.preferences ?? next, next);
}

export async function GET(req: Request) {
  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const session = await getServerSession();
  if (session) {
    const upstream = await forwardToControlPlane<{ preferences?: Record<string, unknown> }>(
      `/v1/player/preferences?user=${encodeURIComponent(session.username)}`,
    );
    if (upstream.ok && upstream.data?.preferences) {
      return NextResponse.json(
        { preferences: sanitizePrefs(upstream.data.preferences, DEFAULT_PREFS) },
        { headers: privateNoStoreHeaders() },
      );
    }
    if (isPgConfigured()) {
      try {
        const preferences = await pgReadPrefs(session.username);
        return NextResponse.json({ preferences }, { headers: privateNoStoreHeaders() });
      } catch {
        // fall through to cookie
      }
    }
  }

  const preferences = await readPrefsFromCookie();
  return NextResponse.json({ preferences }, { headers: privateNoStoreHeaders() });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  let rawText = '';
  try {
    rawText = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body.' }, { status: 400 });
  }

  if (rawText.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large.' }, { status: 413 });
  }

  let body: Partial<Record<string, unknown>> = {};
  try {
    body = JSON.parse(rawText) as Partial<Record<string, unknown>>;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const session = await getServerSession();
  let current = await readPrefsFromCookie();

  if (session && isPgConfigured()) {
    try {
      current = await pgReadPrefs(session.username);
    } catch {
      // keep cookie fallback
    }
  }

  const next = sanitizePrefs(body, current);
  if (typeof body.bio === 'string' && next.bio) {
    const mod = moderateText(next.bio);
    if (!mod.allowed) {
      return NextResponse.json(
        { error: 'Bio contains disallowed content or links.' },
        { status: 400, headers: privateNoStoreHeaders() },
      );
    }
    next.bio = mod.sanitized;
  }

  if (session) {
    const upstream = await forwardToControlPlane<{ preferences?: Record<string, unknown> }>(
      `/v1/player/preferences?user=${encodeURIComponent(session.username)}`,
      { method: 'POST', body: next },
    );
    if (upstream.ok && upstream.data?.preferences) {
      const merged = sanitizePrefs(upstream.data.preferences, next);
      const res = NextResponse.json({ saved: true, preferences: merged }, { headers: privateNoStoreHeaders() });
      res.cookies.set(PREFS_COOKIE, JSON.stringify(merged), {
        httpOnly: true,
        sameSite: 'lax',
        secure: process.env.NODE_ENV === 'production',
        path: '/',
        maxAge: 60 * 60 * 24 * 365,
      });
      return res;
    }
    if (isPgConfigured()) {
      try {
        const merged = await pgWritePrefs(session.username, next);
        const res = NextResponse.json({ saved: true, preferences: merged }, { headers: privateNoStoreHeaders() });
        res.cookies.set(PREFS_COOKIE, JSON.stringify(merged), {
          httpOnly: true,
          sameSite: 'lax',
          secure: process.env.NODE_ENV === 'production',
          path: '/',
          maxAge: 60 * 60 * 24 * 365,
        });
        return res;
      } catch {
        // fall through to cookie
      }
    }
  }

  const res = NextResponse.json(
    { saved: true, preferences: next },
    { headers: privateNoStoreHeaders() },
  );
  res.cookies.set(PREFS_COOKIE, JSON.stringify(next), {
    httpOnly: true,
    sameSite: 'lax',
    secure: process.env.NODE_ENV === 'production',
    path: '/',
    maxAge: 60 * 60 * 24 * 365,
  });
  return res;
}
