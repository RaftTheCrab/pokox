import { NextResponse } from 'next/server';
import { getServerSession, SESSION_COOKIE_NAME } from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { revokeSessionJti } from '@/lib/server/session-revocation';

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  const session = await getServerSession();
  if (session?.jti) {
    await revokeSessionJti(session.jti, session.exp);
  }

  const res = NextResponse.json({ ok: true });
  res.cookies.set(SESSION_COOKIE_NAME, '', {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 0,
  });
  return res;
}
