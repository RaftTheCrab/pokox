import { NextResponse } from 'next/server';
import { getServerSession } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import {
  AVATAR_COOKIE_NAME,
  readAvatarColorsFromCookies,
  sanitizeAvatarColors,
  sealAvatarCookie,
  type AvatarColors,
} from '@/lib/player/avatar';

export async function GET() {
  const colors = await readAvatarColorsFromCookies();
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

  const colors = sanitizeAvatarColors(body);
  const res = NextResponse.json({ saved: true, colors });
  res.cookies.set(AVATAR_COOKIE_NAME, sealAvatarCookie(colors), {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 30,
  });
  return res;
}
