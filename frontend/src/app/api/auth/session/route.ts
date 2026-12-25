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
import { AccountConflictError, findAccountByUid, resolveVerifiedAccount } from '@/lib/server/account-link';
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

  // Always resolve canonical username from the verified Firebase UID when
  // present so stale cookies issued before a fix never fork a new account row.
  let activeUsername = session.username;
  if (session.uid) {
    try {
      const account = await findAccountByUid(session.uid);
      if (account?.username) {
        activeUsername = account.username;
      }
    } catch {
      // Fall back to cookie username if lookup temporarily fails
    }
  }

  // Store-backed: the canonical account row (created on first sign-in) also
  // provisions player state, so balance and avatar follow the player across
  // devices. Contracts unchanged: same fields, same signed-out fallbacks.
  const [wallet, avatarColors] = await Promise.all([
    readWallet(activeUsername),
    readAvatarColors(activeUsername),
  ]);

  return NextResponse.json({
    authenticated: true,
    user: { username: activeUsername },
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
      return { status: 401, message: 'Session expired. Sign in again.' };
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

  let raw = '';
  try {
    raw = await req.text();
  } catch {
    return NextResponse.json({ error: 'Invalid request body' }, { status: 400 });
  }
  if (raw.length > 16_384) {
    return NextResponse.json({ error: 'Payload too large' }, { status: 413 });
  }

  let body: { idToken?: unknown; captchaToken?: unknown; username?: unknown; displayName?: unknown; requireOnboarding?: unknown } = {};
  try {
    body = JSON.parse(raw) as typeof body;
  } catch {
    return NextResponse.json({ error: 'Invalid JSON body' }, { status: 400 });
  }

  if (typeof body.idToken !== 'string') {
    return NextResponse.json({ error: 'Sign-in token missing.' }, { status: 400 });
  }

  const hcaptchaSecret = process.env.HCAPTCHA_SECRET_KEY?.trim();
  if (hcaptchaSecret) {
    const captchaToken = typeof body.captchaToken === 'string' ? body.captchaToken.trim() : '';
    if (!captchaToken) {
      return NextResponse.json({ error: 'Verification check required.' }, { status: 400 });
    }
    try {
      const verifyRes = await fetch('https://api.hcaptcha.com/siteverify', {
        method: 'POST',
        signal: AbortSignal.timeout(4_000),
        headers: { 'Content-Type': 'application/x-www-form-urlencoded' },
        body: new URLSearchParams({
          secret: hcaptchaSecret,
          response: captchaToken,
        }),
      });
      const verifyData = (await verifyRes.json()) as { success?: boolean };
      if (!verifyData.success) {
        return NextResponse.json({ error: 'Verification check failed. Try again.' }, { status: 400 });
      }
    } catch {
      return NextResponse.json({ error: 'Verification service unavailable.' }, { status: 502 });
    }
  }

  let claims;
  try {
    claims = await verifyFirebaseIdToken(body.idToken);
  } catch (err) {
    console.error('[auth/session] verifyFirebaseIdToken failed:', err);
    if (err instanceof FirebaseVerificationError) {
      const { status, message } = errorFor(err.code);
      return NextResponse.json({ error: message }, { status });
    }
    const { status, message } = errorFor('unavailable');
    return NextResponse.json({ error: message }, { status: 502 });
  }

  if (claims.email_verified === false && process.env.POKOX_REQUIRE_EMAIL_VERIFIED !== '0') {
    return NextResponse.json(
      { error: 'Please verify your email address before signing in.' },
      { status: 403 },
    );
  }

  // For Google sign-ins (or when requireOnboarding is true), pause brand-new
  // users before creating an account so they can pick a username, display name,
  // and confirm 13+. Returning users proceed straight through.
  const isGoogle = claims.firebase?.sign_in_provider === 'google.com';
  const requestedUsername =
    typeof body.username === 'string' && /^[a-zA-Z0-9_]{3,20}$/.test(body.username.trim())
      ? body.username.trim()
      : '';
  if ((isGoogle || body.requireOnboarding === true) && !requestedUsername) {
    try {
      const existing = await findAccountByUid(claims.sub);
      if (!existing) {
        return NextResponse.json({
          authenticated: false,
          needsOnboarding: true,
          email: claims.email ?? '',
        });
      }
    } catch (err) {
      console.error('[auth/session] findAccountByUid failed:', err);
      return NextResponse.json({ error: 'Identity service unavailable.' }, { status: 502 });
    }
  }

  // Display username for NEW accounts: use validated sign-up/onboarding
  // username when provided, otherwise fall back to the verified email's local part.
  const email = claims.email ?? `${claims.sub}@users.pokox.local`;
  const fallbackUsername = requestedUsername || email.split('@')[0].slice(0, 32) || claims.sub.slice(0, 32);

  // Resolve (or claim/upgrade/create) the canonical account row for this
  // verified identity. ALWAYS use the canonical `account.username` returned
  // from Postgres for returning users so email logins never fork into a new
  // handle derived from the email prefix!
  let resolvedUsername = fallbackUsername;
  try {
    const account = await resolveVerifiedAccount(claims.sub, fallbackUsername);
    if (account.username) {
      resolvedUsername = account.username;
    }
  } catch (err) {
    if (err instanceof AccountConflictError) {
      return NextResponse.json({ error: err.message }, { status: 409 });
    }
    console.error('[auth/session] resolveVerifiedAccount failed:', err);
    return NextResponse.json({ error: 'Identity service unavailable.' }, { status: 502 });
  }

  const token = createSessionToken(resolvedUsername, claims.sub);
  const res = NextResponse.json({
    authenticated: true,
    user: { username: resolvedUsername },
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
