import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import {
  isPgConfigured,
  pgListFavoritesForUser,
  pgSetFavorite,
} from '@/lib/server/bff-pg-store';

const FAVORITES_COOKIE = 'pokox_favorites_v1';
const MAX_FAVORITES = 50;
const MAX_BODY_BYTES = 512;
const WORD_PATTERN = /^[a-z0-9][a-z0-9_-]{0,47}$/i;

function sanitizeList(raw: unknown): string[] {
  if (!Array.isArray(raw)) return [];
  const seen = new Set<string>();
  const out: string[] = [];
  for (const item of raw) {
    if (typeof item !== 'string') continue;
    const normalized = item.trim().toLowerCase();
    if (!WORD_PATTERN.test(normalized) || seen.has(normalized)) continue;
    seen.add(normalized);
    out.push(normalized);
    if (out.length >= MAX_FAVORITES) break;
  }
  return out;
}

async function readFavorites(): Promise<string[]> {
  try {
    const jar = await cookies();
    const raw = jar.get(FAVORITES_COOKIE)?.value;
    if (!raw || raw.length > 4096) return [];
    return sanitizeList(JSON.parse(raw));
  } catch {
    return [];
  }
}

export async function GET() {
  const session = await getServerSession();
  const ownerKey = session ? (session.uid ?? session.username) : null;
  if (ownerKey) {
    const upstream = await forwardToControlPlane<{ favorites: string[] }>(
      `/v1/player/favorites?user=${encodeURIComponent(ownerKey)}`,
    );
    if (upstream.ok && Array.isArray(upstream.data?.favorites)) {
      return NextResponse.json(
        { favorites: upstream.data.favorites },
        { headers: privateNoStoreHeaders() },
      );
    }
  }
  const favorites = ownerKey && isPgConfigured()
    ? await pgListFavoritesForUser(ownerKey)
    : await readFavorites();
  return NextResponse.json({ favorites }, { headers: privateNoStoreHeaders() });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body.' }, { status: 400 });
  }
  if (raw.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large.' }, { status: 413 });
  }

  let body: { word?: unknown; action?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const word = typeof body.word === 'string' ? body.word.trim().toLowerCase() : '';
  if (!WORD_PATTERN.test(word)) {
    return NextResponse.json({ error: 'Invalid experience word.' }, { status: 400 });
  }

  const session = await getServerSession();
  if (session) {
    const ownerKey = session.uid ?? session.username;
    const action = body.action === 'add' ? 'add' : body.action === 'remove' ? 'remove' : undefined;
    const upstream = await forwardToControlPlane<{ favorited: boolean; favorites: string[] }>(
      `/v1/player/favorites?user=${encodeURIComponent(ownerKey)}`,
      { method: 'POST', body: { word, action } },
    );
    if (upstream.ok && Array.isArray(upstream.data?.favorites)) {
      return NextResponse.json(
        { favorited: Boolean(upstream.data.favorited), favorites: upstream.data.favorites },
        { headers: privateNoStoreHeaders() },
      );
    }
    if (isPgConfigured()) {
      const { favorited, favorites } = await pgSetFavorite(ownerKey, word, action);
      return NextResponse.json(
        { favorited, favorites },
        { headers: privateNoStoreHeaders() },
      );
    }
  }

  const current = await readFavorites();
  const exists = current.includes(word);
  let next: string[];
  if (body.action === 'add') {
    next = exists ? current : [word, ...current].slice(0, MAX_FAVORITES);
  } else if (body.action === 'remove') {
    next = current.filter((w) => w !== word);
  } else {
    // Default toggle behavior
    next = exists ? current.filter((w) => w !== word) : [word, ...current].slice(0, MAX_FAVORITES);
  }

  const favorited = next.includes(word);
  const res = NextResponse.json(
    { favorited, favorites: next },
    { headers: privateNoStoreHeaders() },
  );
  res.cookies.set(FAVORITES_COOKIE, JSON.stringify(next), {
    httpOnly: true,
    sameSite: 'lax',
    secure: process.env.NODE_ENV === 'production',
    path: '/',
    maxAge: 60 * 60 * 24 * 365,
  });
  return res;
}
