import { randomBytes } from 'node:crypto';
import { NextResponse } from 'next/server';
import { cookies } from 'next/headers';
import { getServerSession } from '@/lib/auth/session';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';

const KEYS_COOKIE_NAME = 'pokox_studio_keys';

export interface StudioApiKeyMeta {
  id: string;
  label: string;
  prefix: string;
  scopes: string[];
  createdAt: string;
}

async function readKeys(): Promise<StudioApiKeyMeta[]> {
  const store = await cookies();
  const raw = store.get(KEYS_COOKIE_NAME)?.value;
  const parsed = unsealSignedJson<StudioApiKeyMeta[]>(raw);
  return Array.isArray(parsed) ? parsed : [];
}

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ authenticated: false, keys: [] });
  }
  const keys = await readKeys();
  return NextResponse.json({ authenticated: true, keys });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  // Publish tier (plan 27 §2.2): 5/hr — per user, IP fallback signed-out.
  const limited = enforceRateLimit(req, 'publish', session?.username ?? clientIpFrom(req));
  if (limited) return limited;
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }

  let body: { label?: unknown; scopes?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const label = typeof body.label === 'string' ? body.label.trim() : '';
  if (label.length < 2 || label.length > 40) {
    return NextResponse.json({ error: 'Key label must be 2–40 characters.' }, { status: 400 });
  }

  const allowedScopes = new Set(['games_read', 'publish_submit']);
  const scopes = Array.isArray(body.scopes)
    ? body.scopes.filter((s): s is string => typeof s === 'string' && allowedScopes.has(s))
    : ['games_read'];

  const rawSecret = `poko_dev_${randomBytes(18).toString('hex')}`;
  const meta: StudioApiKeyMeta = {
    id: randomBytes(6).toString('hex'),
    label,
    prefix: rawSecret.slice(0, 15) + '…',
    scopes: scopes.length > 0 ? scopes : ['games_read'],
    createdAt: new Date().toISOString(),
  };

  const keys = [meta, ...(await readKeys())].slice(0, 10);
  const res = NextResponse.json({ key: meta, plaintextSecret: rawSecret, keys });
  res.cookies.set(KEYS_COOKIE_NAME, sealSignedJson(keys), {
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
  if (!session) {
    return NextResponse.json({ error: 'Sign in required.' }, { status: 401 });
  }
  const { searchParams } = new URL(req.url);
  const id = searchParams.get('id');
  const keys = (await readKeys()).filter((k) => k.id !== id);
  const res = NextResponse.json({ keys });
  res.cookies.set(KEYS_COOKIE_NAME, sealSignedJson(keys), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  return res;
}
