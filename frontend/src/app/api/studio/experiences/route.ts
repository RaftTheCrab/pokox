import { randomUUID } from 'node:crypto';
import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { moderateText } from '@/lib/moderation/filter';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import { ensureSchema, getPool, withFreshRead } from '@/lib/server/pg';

export interface StudioExperience {
  id: string;
  owner: string;
  name: string;
  genre: string;
  visibility: 'public' | 'private';
  description: string;
  visits: number;
  createdAt: string;
  updatedAt: string;
}

interface ExpRow {
  id: string;
  owner_username: string;
  name: string;
  genre: string;
  visibility: string;
  description: string;
  visits: number;
  created_at: Date | string;
  updated_at: Date | string;
}

function mapRow(r: ExpRow): StudioExperience {
  return {
    id: r.id,
    owner: r.owner_username,
    name: r.name,
    genre: r.genre || 'Adventure',
    visibility: r.visibility === 'public' ? 'public' : 'private',
    description: r.description || '',
    visits: Number(r.visits ?? 0),
    createdAt: r.created_at instanceof Date ? r.created_at.toISOString() : String(r.created_at),
    updatedAt: r.updated_at instanceof Date ? r.updated_at.toISOString() : String(r.updated_at),
  };
}

async function pgList(owner: string): Promise<StudioExperience[]> {
  await ensureSchema();
  return withFreshRead(async (client) => {
    const res = await client.query<ExpRow>(
      `SELECT id, owner_username, name, genre, visibility, description, visits, created_at, updated_at
         FROM portal.studio_experiences
        WHERE lower(owner_username) = $1
        ORDER BY updated_at DESC
        LIMIT 50`,
      [owner.trim().toLowerCase()],
    );
    return res.rows.map(mapRow);
  });
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, experiences: [] },
      { headers: privateNoStoreHeaders() },
    );
  }
  const upstream = await forwardToControlPlane<{ experiences?: StudioExperience[] }>(
    `/v1/studio/experiences?user=${encodeURIComponent(session.username)}`,
  );
  if (upstream.ok && Array.isArray(upstream.data?.experiences)) {
    return NextResponse.json(
      { authenticated: true, experiences: upstream.data.experiences },
      { headers: privateNoStoreHeaders() },
    );
  }
  const experiences = await pgList(session.username);
  return NextResponse.json(
    { authenticated: true, experiences },
    { headers: privateNoStoreHeaders() },
  );
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'default', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { name?: unknown; genre?: unknown; visibility?: unknown; description?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const rawName = typeof body.name === 'string' ? body.name.trim() : '';
  const genre = typeof body.genre === 'string' ? body.genre.trim().slice(0, 40) || 'Adventure' : 'Adventure';
  const visibility: 'public' | 'private' = body.visibility === 'public' ? 'public' : 'private';
  const rawDescription = typeof body.description === 'string' ? body.description.trim().slice(0, 300) : '';

  if (rawName.length < 3 || rawName.length > 50) {
    return NextResponse.json({ error: 'Experience name must be 3–50 characters.' }, { status: 400 });
  }
  const nameMod = moderateText(rawName);
  const descMod = rawDescription ? moderateText(rawDescription) : { allowed: true, sanitized: '', flagged: false, reasons: [] };
  if (!nameMod.allowed || !descMod.allowed) {
    return NextResponse.json({ error: 'Experience name or description violates moderation rules.' }, { status: 400 });
  }
  const name = nameMod.sanitized;
  const description = descMod.sanitized;

  const upstream = await forwardToControlPlane<{ experience?: StudioExperience; experiences?: StudioExperience[] }>(
    `/v1/studio/experiences?user=${encodeURIComponent(session.username)}`,
    { method: 'POST', body: { name, genre, visibility, description } },
  );
  if (upstream.ok && Array.isArray(upstream.data?.experiences)) {
    return NextResponse.json(
      { created: true, experience: upstream.data.experience, experiences: upstream.data.experiences },
      { status: 201, headers: privateNoStoreHeaders() },
    );
  }

  await ensureSchema();
  const id = `exp_${randomUUID().slice(0, 8)}`;
  const res = await getPool().query<ExpRow>(
    `INSERT INTO portal.studio_experiences (id, owner_username, name, genre, visibility, description)
     VALUES ($1, $2, $3, $4, $5, $6)
     RETURNING id, owner_username, name, genre, visibility, description, visits, created_at, updated_at`,
    [id, session.username, name, genre, visibility, description],
  );
  const experience = mapRow(res.rows[0]);
  const experiences = await pgList(session.username);
  return NextResponse.json(
    { created: true, experience, experiences },
    { status: 201, headers: privateNoStoreHeaders() },
  );
}

export async function PATCH(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'default', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  let body: { id?: unknown; visibility?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body.' }, { status: 400 });
  }

  const id = typeof body.id === 'string' ? body.id.trim() : '';
  const visibility: 'public' | 'private' = body.visibility === 'public' ? 'public' : 'private';
  if (!id) {
    return NextResponse.json({ error: 'Missing experience ID.' }, { status: 400 });
  }

  const upstream = await forwardToControlPlane<{ experiences?: StudioExperience[] }>(
    `/v1/studio/experiences?user=${encodeURIComponent(session.username)}`,
    { method: 'PATCH', body: { id, visibility } },
  );
  if (upstream.ok && Array.isArray(upstream.data?.experiences)) {
    return NextResponse.json(
      { experiences: upstream.data.experiences },
      { headers: privateNoStoreHeaders() },
    );
  }

  await ensureSchema();
  await getPool().query(
    `UPDATE portal.studio_experiences
        SET visibility = $3, updated_at = now()
      WHERE id = $1 AND lower(owner_username) = $2`,
    [id, session.username.trim().toLowerCase(), visibility],
  );
  const experiences = await pgList(session.username);
  return NextResponse.json({ experiences }, { headers: privateNoStoreHeaders() });
}

export async function DELETE(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }
  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'default', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Please sign in first.' }, { status: 401 });
  }

  const url = new URL(req.url);
  const id = (url.searchParams.get('id') ?? '').trim();
  if (!id) {
    return NextResponse.json({ error: 'Missing experience ID.' }, { status: 400 });
  }

  const upstream = await forwardToControlPlane<{ experiences?: StudioExperience[] }>(
    `/v1/studio/experiences?user=${encodeURIComponent(session.username)}&id=${encodeURIComponent(id)}`,
    { method: 'DELETE' },
  );
  if (upstream.ok && Array.isArray(upstream.data?.experiences)) {
    return NextResponse.json(
      { experiences: upstream.data.experiences },
      { headers: privateNoStoreHeaders() },
    );
  }

  await ensureSchema();
  await getPool().query(
    `DELETE FROM portal.studio_experiences
      WHERE id = $1 AND lower(owner_username) = $2`,
    [id, session.username.trim().toLowerCase()],
  );
  const experiences = await pgList(session.username);
  return NextResponse.json({ experiences }, { headers: privateNoStoreHeaders() });
}
