import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { randomUUID } from 'node:crypto';
import { getServerSession } from '@/lib/auth/session';
import { moderateText } from '@/lib/moderation/filter';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import {
  isPgConfigured,
  pgCreateCommunity,
  pgListCommunities,
  pgSetCommunityMembership,
  pgUpdateCommunityIcon,
} from '@/lib/server/bff-pg-store';

const COMMUNITIES_COOKIE = 'pokox_communities_v1';
const MAX_COMMUNITIES = 25;
const MAX_BODY_BYTES = 900_000;
const ICON_RE = /^data:image\/(png|jpeg|webp);base64,/i;

export interface CommunityEntry {
  id: string;
  name: string;
  description: string;
  owner: string;
  members: number;
  joined: boolean;
  iconUrl?: string;
  isPrivate?: boolean;
  shout?: string;
  createdAt: string;
}

function sanitize(raw: unknown): CommunityEntry[] {
  if (!Array.isArray(raw)) return [];
  const out: CommunityEntry[] = [];
  for (const item of raw) {
    if (!item || typeof item !== 'object') continue;
    const c = item as Partial<CommunityEntry>;
    if (typeof c.id !== 'string' || typeof c.name !== 'string' || typeof c.owner !== 'string') continue;
    out.push({
      id: c.id.slice(0, 64),
      name: c.name.slice(0, 50),
      description: typeof c.description === 'string' ? c.description.slice(0, 200) : '',
      owner: c.owner.slice(0, 32),
      members: typeof c.members === 'number' && c.members >= 1 ? c.members : 1,
      joined: Boolean(c.joined),
      iconUrl: typeof c.iconUrl === 'string' && ICON_RE.test(c.iconUrl) ? c.iconUrl : undefined,
      isPrivate: Boolean(c.isPrivate),
      shout: typeof c.shout === 'string' ? c.shout : undefined,
      createdAt: typeof c.createdAt === 'string' ? c.createdAt : new Date().toISOString(),
    });
    if (out.length >= MAX_COMMUNITIES) break;
  }
  return out;
}

async function readCommunities(): Promise<CommunityEntry[]> {
  try {
    const jar = await cookies();
    const raw = jar.get(COMMUNITIES_COOKIE)?.value;
    if (!raw || raw.length > 16384) return [];
    return sanitize(JSON.parse(raw));
  } catch {
    return [];
  }
}

function normalizeCommunityOwners(
  communities: CommunityEntry[],
  session: { uid?: string; username: string } | null,
): CommunityEntry[] {
  if (!session?.uid) return communities;
  const uidLower = session.uid.toLowerCase();
  return communities.map((c) =>
    c.owner.toLowerCase() === uidLower ? { ...c, owner: session.username } : c,
  );
}

export async function GET() {
  const session = await getServerSession();
  const viewerKey = session ? (session.uid ?? session.username) : null;
  const qs = viewerKey ? `?viewer=${encodeURIComponent(viewerKey)}` : '';
  const upstream = await forwardToControlPlane<{ communities: CommunityEntry[] }>(
    `/v1/communities${qs}`,
  );
  if (upstream.ok && Array.isArray(upstream.data?.communities)) {
    return NextResponse.json(
      { authenticated: Boolean(session), communities: normalizeCommunityOwners(upstream.data.communities, session) },
      { headers: privateNoStoreHeaders() },
    );
  }
  const communities = isPgConfigured()
    ? await pgListCommunities(viewerKey)
    : await readCommunities();
  return NextResponse.json(
    { authenticated: Boolean(session), communities: normalizeCommunityOwners(communities, session) },
    { headers: privateNoStoreHeaders() },
  );
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body.' }, { status: 400 });
  }
  if (raw.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large. Try a smaller icon image.' }, { status: 413 });
  }

  let body: { action?: unknown; id?: unknown; name?: unknown; description?: unknown; iconUrl?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const rawIcon = typeof body.iconUrl === 'string' ? body.iconUrl.trim() : '';
  const iconUrl = rawIcon && ICON_RE.test(rawIcon) && rawIcon.length <= 750_000 ? rawIcon : undefined;

  const ownerKey = session.uid ?? session.username;
  if (body.action === 'create') {
    const rawName = typeof body.name === 'string' ? body.name.trim() : '';
    const rawDescription = typeof body.description === 'string' ? body.description.trim().slice(0, 200) : '';
    if (rawName.length < 3 || rawName.length > 50) {
      return NextResponse.json({ error: 'Name must be 3–50 characters.' }, { status: 400 });
    }
    const nameMod = moderateText(rawName);
    const descMod = rawDescription ? moderateText(rawDescription) : { allowed: true, sanitized: '', flagged: false, reasons: [] };
    if (!nameMod.allowed || !descMod.allowed) {
      return NextResponse.json({ error: 'Community name or description violates moderation rules.' }, { status: 400 });
    }
    const name = nameMod.sanitized;
    const description = descMod.sanitized;
    body.name = name;
    body.description = description;
    const upstream = await forwardToControlPlane<{ ok: boolean; communities: CommunityEntry[] }>(
      `/v1/communities?user=${encodeURIComponent(session.username)}`,
      { method: 'POST', body: { action: 'create', name, description, iconUrl } },
    );
    if (upstream.ok && Array.isArray(upstream.data?.communities)) {
      return NextResponse.json({ ok: true, communities: normalizeCommunityOwners(upstream.data.communities, session) }, { headers: privateNoStoreHeaders() });
    }
  } else if (body.action === 'join' || body.action === 'leave') {
    const id = typeof body.id === 'string' ? body.id : '';
    const upstream = await forwardToControlPlane<{ ok: boolean; communities: CommunityEntry[] }>(
      `/v1/communities?user=${encodeURIComponent(ownerKey)}`,
      { method: 'POST', body: { action: body.action, id } },
    );
    if (upstream.ok && Array.isArray(upstream.data?.communities)) {
      return NextResponse.json({ ok: true, communities: normalizeCommunityOwners(upstream.data.communities, session) }, { headers: privateNoStoreHeaders() });
    }
  }

  if (isPgConfigured()) {
    if (body.action === 'create') {
      const name = typeof body.name === 'string' ? body.name.trim() : '';
      const description = typeof body.description === 'string' ? body.description.trim().slice(0, 200) : '';
      if (name.length < 3 || name.length > 50) {
        return NextResponse.json({ error: 'Name must be 3–50 characters.' }, { status: 400 });
      }
      const communities = await pgCreateCommunity(session.username, name, description, iconUrl);
      return NextResponse.json({ ok: true, communities: normalizeCommunityOwners(communities, session) }, { headers: privateNoStoreHeaders() });
    }
    if (body.action === 'update_icon') {
      const id = typeof body.id === 'string' ? body.id : '';
      if (!id) return NextResponse.json({ error: 'Missing community ID.' }, { status: 400 });
      const communities = await pgUpdateCommunityIcon(session.username, id, iconUrl ?? null);
      return NextResponse.json({ ok: true, communities: normalizeCommunityOwners(communities, session) }, { headers: privateNoStoreHeaders() });
    }
    if (body.action === 'join' || body.action === 'leave') {
      const id = typeof body.id === 'string' ? body.id : '';
      const communities = await pgSetCommunityMembership(session.uid ?? session.username, id, body.action === 'join');
      return NextResponse.json({ ok: true, communities: normalizeCommunityOwners(communities, session) }, { headers: privateNoStoreHeaders() });
    }
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const current = await readCommunities();
  let next = current;

  if (body.action === 'create') {
    const rawName = typeof body.name === 'string' ? body.name.trim() : '';
    const rawDescription = typeof body.description === 'string' ? body.description.trim().slice(0, 200) : '';
    if (rawName.length < 3 || rawName.length > 50) {
      return NextResponse.json({ error: 'Name must be 3–50 characters.' }, { status: 400 });
    }
    const nameMod = moderateText(rawName);
    const descMod = rawDescription ? moderateText(rawDescription) : { allowed: true, sanitized: '', flagged: false, reasons: [] };
    if (!nameMod.allowed || !descMod.allowed) {
      return NextResponse.json({ error: 'Community name or description violates moderation rules.' }, { status: 400 });
    }
    const name = nameMod.sanitized;
    const description = descMod.sanitized;
    body.name = name;
    body.description = description;
    const created: CommunityEntry = {
      id: `grp_${randomUUID().slice(0, 8)}`,
      name,
      description,
      owner: session.username,
      members: 1,
      joined: true,
      iconUrl,
      createdAt: new Date().toISOString(),
    };
    next = [created, ...current].slice(0, MAX_COMMUNITIES);
  } else if (body.action === 'join' || body.action === 'leave') {
    const id = typeof body.id === 'string' ? body.id : '';
    const join = body.action === 'join';
    next = current.map((c) => {
      if (c.id !== id) return c;
      if (c.joined === join) return c;
      return { ...c, joined: join, members: Math.max(1, c.members + (join ? 1 : -1)) };
    });
  } else {
    return NextResponse.json({ error: 'Invalid action.' }, { status: 400 });
  }

  const res = NextResponse.json(
    { ok: true, communities: next },
    { headers: privateNoStoreHeaders() },
  );
  res.cookies.set(COMMUNITIES_COOKIE, JSON.stringify(next), {
    httpOnly: true,
    sameSite: 'lax',
    secure: process.env.NODE_ENV === 'production',
    path: '/',
    maxAge: 60 * 60 * 24 * 365,
  });
  return res;
}
