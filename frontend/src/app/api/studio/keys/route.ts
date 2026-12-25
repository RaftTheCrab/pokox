import { randomBytes } from 'node:crypto';
import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';
import {
  isPgConfigured,
  pgCreateStudioKey,
  pgListStudioKeys,
  pgRevokeStudioKey,
} from '@/lib/server/bff-pg-store';

const KEYS_COOKIE_NAME = 'pokox_studio_keys';
const MAX_BODY_BYTES = 512;

export interface StudioApiKeyMeta {
  id: string;
  label: string;
  prefix: string;
  scopes: string[];
  createdAt: string;
  owner?: string;
}

async function readAllKeys(): Promise<StudioApiKeyMeta[]> {
  const store = await cookies();
  const raw = store.get(KEYS_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<StudioApiKeyMeta[]>(raw);
  return Array.isArray(parsed) ? parsed : [];
}

function ownerKeyFor(session: { uid?: string; username: string }): string {
  return (session.uid ?? session.username).toLowerCase();
}

async function readKeysFor(owner: string): Promise<StudioApiKeyMeta[]> {
  const all = await readAllKeys();
  return all.filter((k) => k.owner === owner);
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { authenticated: false, keys: [] },
      { headers: privateNoStoreHeaders() },
    );
  }
  const owner = ownerKeyFor(session);
  const upstream = await forwardToControlPlane<{ keys: StudioApiKeyMeta[] }>(
    `/v1/studio/keys?user=${encodeURIComponent(owner)}`,
  );
  if (upstream.ok && Array.isArray(upstream.data?.keys)) {
    return NextResponse.json(
      { authenticated: true, keys: upstream.data.keys },
      { headers: privateNoStoreHeaders() },
    );
  }
  const usePg = isPgConfigured();
  if (!usePg && process.env.NODE_ENV === 'production') {
    return NextResponse.json(
      { error: 'API key store is unavailable.' },
      { status: 503, headers: privateNoStoreHeaders() },
    );
  }
  const keys = usePg ? await pgListStudioKeys(owner) : await readKeysFor(owner);
  return NextResponse.json(
    { authenticated: true, keys },
    { headers: privateNoStoreHeaders() },
  );
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'publish', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body' }, { status: 400 });
  }
  if (raw.length > MAX_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large' }, { status: 413 });
  }

  let body: { label?: unknown; scopes?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const label = typeof body.label === 'string' ? body.label.trim() : '';
  if (label.length < 2 || label.length > 80) {
    return NextResponse.json({ error: 'Key label must be 2–80 characters.' }, { status: 400 });
  }

  // Mirrors poko::publishing::ApiScope in server/publishing/developer_api_keys.hpp
  const allowedScopes = new Set([
    'games:read',
    'releases:read',
    'releases:publish',
    'analytics:read',
    'revenue:read',
    'webhooks:manage',
  ]);
  const scopes = Array.isArray(body.scopes)
    ? body.scopes.filter((s): s is string => typeof s === 'string' && allowedScopes.has(s))
    : ['games:read'];

  const owner = ownerKeyFor(session);
  const finalScopes = scopes.length > 0 ? scopes : ['games:read'];
  const upstream = await forwardToControlPlane<{ key: StudioApiKeyMeta; plaintextSecret?: string; keys: StudioApiKeyMeta[] }>(
    `/v1/studio/keys?user=${encodeURIComponent(owner)}`,
    { method: 'POST', body: { label, scopes: finalScopes } },
  );
  if (upstream.ok && upstream.data?.key) {
    return NextResponse.json(
      {
        key: upstream.data.key,
        plaintextSecret: upstream.data.plaintextSecret,
        keys: Array.isArray(upstream.data.keys) ? upstream.data.keys : [upstream.data.key],
      },
      { headers: privateNoStoreHeaders() },
    );
  }

  const rawSecret = `poko_dev_${randomBytes(18).toString('hex')}`;
  const usePg = isPgConfigured();
  if (!usePg && process.env.NODE_ENV === 'production') {
    return NextResponse.json(
      { error: 'API key store is unavailable.' },
      { status: 503, headers: privateNoStoreHeaders() },
    );
  }

  const id = randomBytes(6).toString('hex');
  const prefix = rawSecret.slice(0, 8) + '…';

  if (usePg) {
    const { key, keys } = await pgCreateStudioKey(id, owner, label, prefix, rawSecret, finalScopes);
    return NextResponse.json(
      { key, plaintextSecret: rawSecret, keys },
      { headers: privateNoStoreHeaders() },
    );
  }

  const meta: StudioApiKeyMeta = {
    id,
    label,
    prefix,
    scopes: finalScopes,
    createdAt: new Date().toISOString(),
    owner,
  };

  const allKeys = [meta, ...(await readAllKeys())].slice(0, 40);
  const keys = allKeys.filter((k) => k.owner === owner).slice(0, 20);
  const res = NextResponse.json(
    { key: meta, plaintextSecret: rawSecret, keys },
    { headers: privateNoStoreHeaders() },
  );
  res.cookies.set(KEYS_COOKIE_NAME, sealSignedJson(allKeys), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  return res;
}

export async function DELETE(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  const limited = enforceRateLimit(req, 'publish', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  const owner = ownerKeyFor(session);
  const { searchParams } = new URL(req.url);
  const id = (searchParams.get('id') ?? '').slice(0, 32);
  if (id) {
    const upstream = await forwardToControlPlane<{ keys: StudioApiKeyMeta[] }>(
      `/v1/studio/keys?user=${encodeURIComponent(owner)}&id=${encodeURIComponent(id)}`,
      { method: 'DELETE' },
    );
    if (upstream.ok && Array.isArray(upstream.data?.keys)) {
      return NextResponse.json({ keys: upstream.data.keys }, { headers: privateNoStoreHeaders() });
    }
  }
  const usePg = isPgConfigured();
  if (!usePg && process.env.NODE_ENV === 'production') {
    return NextResponse.json(
      { error: 'API key store is unavailable.' },
      { status: 503, headers: privateNoStoreHeaders() },
    );
  }
  if (usePg) {
    const keys = await pgRevokeStudioKey(owner, id);
    return NextResponse.json({ keys }, { headers: privateNoStoreHeaders() });
  }
  const allKeys = (await readAllKeys()).filter((k) => !(k.id === id && k.owner === owner));
  const keys = allKeys.filter((k) => k.owner === owner);
  const res = NextResponse.json({ keys }, { headers: privateNoStoreHeaders() });
  res.cookies.set(KEYS_COOKIE_NAME, sealSignedJson(allKeys), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  return res;
}
