import { NextResponse } from 'next/server';
import {
  createSessionToken,
  getServerSession,
  SESSION_COOKIE_NAME,
} from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { ensureAccount, readAvatarColors, readWallet } from '@/lib/server/store';
import { DEFAULT_AVATAR } from '@/lib/player/avatar';

export async function GET() {
  const session = await getServerSession();
  if (!session) {
    return NextResponse.json({
      authenticated: false,
      user: null,
      balance: 0,
      avatarColors: DEFAULT_AVATAR,
    });
  }

  // Store-backed: the canonical account row (created on first sign-in) also
  // provisions player state, so balance and avatar follow the player across
  // devices. Contracts unchanged: same fields, same signed-out fallbacks.
  const [wallet, avatarColors] = await Promise.all([
    readWallet(session.username),
    readAvatarColors(session.username),
  ]);

  return NextResponse.json({
    authenticated: true,
    user: { username: session.username },
    balance: wallet.balance,
    avatarColors,
  });
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  let body: { username?: unknown; password?: unknown; mode?: unknown; ageConfirmed?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  const rawUsername = typeof body.username === 'string' ? body.username.trim() : '';
  if (rawUsername.length < 3 || rawUsername.length > 32) {
    return NextResponse.json(
      { error: 'Username or email must be 3–32 characters.' },
      { status: 400 },
    );
  }

  const rawPassword = typeof body.password === 'string' ? body.password : '';
  if (rawPassword.length < 6 || rawPassword.length > 128) {
    return NextResponse.json(
      { error: 'Password must be 6–128 characters.' },
      { status: 400 },
    );
  }

  if (body.mode === 'signup' && body.ageConfirmed !== true) {
    return NextResponse.json(
      { error: 'You must confirm you are 13+ to create an online account.' },
      { status: 403 },
    );
  }

  // Store-backed: the account row is provisioned (or adopted) at signup so
  // the signed token resolves to a canonical account on every later request.
  await ensureAccount(rawUsername);

  const token = createSessionToken(rawUsername);
  const res = NextResponse.json({
    authenticated: true,
    user: { username: rawUsername },
  });

  res.cookies.set(SESSION_COOKIE_NAME, token, {
    httpOnly: true,
    secure: process.env.NODE_ENV === 'production',
    sameSite: 'lax',
    path: '/',
    maxAge: 60 * 60 * 24 * 7,
  });

  return res;
}
