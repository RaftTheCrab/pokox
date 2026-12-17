import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { readAvatarColors, writeAvatarColors } from '@/lib/server/store';
import { DEFAULT_AVATAR, type AvatarColors } from '@/lib/player/avatar';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ colors: DEFAULT_AVATAR });
  }
  const colors = await readAvatarColors(session.username);
  return NextResponse.json({ colors });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({ error: 'Please sign in to save your avatar.' }, { status: 401 });
  }

  let body: Partial<AvatarColors> = {};
  try {
    body = (await req.json()) as Partial<AvatarColors>;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  // Sanitization and persistence both live in the store (spec: gates are
  // store-owned). Same response shape as the cookie era: { saved, colors }.
  const colors = await writeAvatarColors(session.username, body);
  return NextResponse.json({ saved: true, colors });
}
