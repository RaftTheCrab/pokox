// OD-8 D2 — Session route. GET is unchanged (same contract). POST now
// requires a FULLY VERIFIED Firebase ID token: signature against Google's
// public keys, expiry, audience, issuer, subject. The username-only path is
// gone — no session is issued on an unverified identity. Response contracts
// (shapes, error field) are unchanged; failure modes are distinct and honest.
import { NextResponse } from 'next/server';
import {
  createSessionToken,
  getServerSession,
  SESSION_COOKIE_NAME,
} from '@/lib/auth/session';
import { isSameOriginRequest } from '@/lib/security/csrf';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { readAvatarColors, readWallet } from '@/lib/server/store';
import { resolveVerifiedAccount } from '@/lib/server/account-link';
import {
  FirebaseVerificationError,
  verifyFirebaseIdToken,
} from '@/lib/server/firebase-verify';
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

function errorFor(code: string): { status: number; message: string } {
  switch (code) {
    case 'missing-token':
      return { status: 400, message: 'Sign-in token missing.' };
    case 'malformed-token':
      return { status: 400, message: 'Sign-in token is malformed.' };
    case 'invalid-signature':
      return { status: 401, message: 'Sign-in token failed verification.' };
    case 'expired-token':
      return { status: 401, message: 'Session expired — sign in again.' };
    case 'invalid-audience':
    case 'invalid-issuer':
      return { status: 401, message: 'Sign-in token was not issued for this app.' };
    case 'invalid-subject':
      return { status: 401, message: 'Sign-in token has no subject.' };
    default:
      // Non-rejection failure (env/config/Google unreachable): honest 502,
      // never a session.
      return { status: 502, message: 'Identity service unavailable.' };
  }
}

export async function POST(req: Request) {
  if (!isSameOriginRequest(req)) {
    return NextResponse.json({ error: 'Cross-origin request blocked.' }, { status: 403 });
  }

  // Auth tier (plan 27 §2.2): per-IP — no session exists before sign-in, and
  // this route mints sessions and hits Postgres on every accepted attempt.
  const limited = enforceRateLimit(req, 'auth', clientIpFrom(req));
  if (limited) return limited;

  let body: { idToken?: unknown } = {};
  try {
    body = (await req.json()) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  if (typeof body.idToken !== 'string') {
    return NextResponse.json({ error: 'Sign-in token missing.' }, { status: 400 });
  }

  let claims;
  try {
    claims = await verifyFirebaseIdToken(body.idToken);
  } catch (err) {
    if (err instanceof FirebaseVerificationError) {
      const { status, message } = errorFor(err.code);
      return NextResponse.json({ error: message }, { status });
    }
    const { status, message } = errorFor('unavailable');
    return NextResponse.json({ error: message }, { status: 502 });
  }

  // Display username: the verified email's local part (emails are unique per
  // Firebase user). The client never supplies it.
  const email = claims.email ?? `${claims.sub}@users.pokox.local`;
  const username = email.split('@')[0].slice(0, 32) || claims.sub.slice(0, 32);

  // Resolve (or claim/upgrade/create) the canonical account row for this
  // verified identity. Throws only on infrastructure failure -> 502.
  try {
    await resolveVerifiedAccount(claims.sub, username);
  } catch {
    return NextResponse.json({ error: 'Identity service unavailable.' }, { status: 502 });
  }

  const token = createSessionToken(username, claims.sub);
  const res = NextResponse.json({
    authenticated: true,
    user: { username },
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
