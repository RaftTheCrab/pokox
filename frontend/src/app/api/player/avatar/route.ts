import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { privateNoStoreHeaders } from '@/lib/server/bff-cache';
import { readAvatarColors, writeAvatarColors } from '@/lib/server/store';
import { DEFAULT_AVATAR, type AvatarColors } from '@/lib/player/avatar';

const MAX_AVATAR_BODY_BYTES = 512;

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json(
      { colors: DEFAULT_AVATAR },
      { headers: privateNoStoreHeaders() },
    );
  }
  const colors = await readAvatarColors(session.username);
  return NextResponse.json(
    { colors },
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
    return NextResponse.json({ error: 'Please sign in to save your avatar.' }, { status: 401 });
  }

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body' }, { status: 400 });
  }

  if (raw.length > MAX_AVATAR_BODY_BYTES) {
    return NextResponse.json({ error: 'Payload too large' }, { status: 413 });
  }

  let body: Partial<AvatarColors> = {};
  try {
    body = JSON.parse(raw) as Partial<AvatarColors>;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const colors = await writeAvatarColors(session.username, body);
  return NextResponse.json(
    { saved: true, colors },
    { headers: privateNoStoreHeaders() },
  );
}
