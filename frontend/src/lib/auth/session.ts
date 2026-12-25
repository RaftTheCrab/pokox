import { randomUUID } from 'node:crypto';
import { cookies } from 'next/headers';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';
import { isSessionJtiRevoked } from '@/lib/server/session-revocation';
import { findAccountByUid } from '@/lib/server/account-link';

export const SESSION_COOKIE_NAME = 'pokox_session';
const SESSION_TTL_SECONDS = 60 * 60 * 24 * 7;
const UID_CACHE_TTL_MS = 30_000;
const UID_USERNAME_CACHE = new Map<string, { username: string; expiresAt: number }>();

async function resolveCanonicalUsername(uid: string): Promise<string | null> {
  const now = Date.now();
  const cached = UID_USERNAME_CACHE.get(uid);
  if (cached && cached.expiresAt > now) {
    return cached.username;
  }
  const account = await findAccountByUid(uid);
  if (account?.username) {
    // Keep cache bounded
    if (UID_USERNAME_CACHE.size > 500) UID_USERNAME_CACHE.clear();
    UID_USERNAME_CACHE.set(uid, { username: account.username, expiresAt: now + UID_CACHE_TTL_MS });
    return account.username;
  }
  return null;
}

export interface SessionPayload {
  username: string;
  /** The Firebase uid (claims.sub) of the verified identity, when the session was minted after OD-3. */
  uid?: string;
  /** Unique session identifier used for server-side revocation on logout. */
  jti?: string;
  iat: number;
  exp: number;
}

export function createSessionToken(username: string, uid?: string): string {
  const now = Math.floor(Date.now() / 1000);
  const payload: SessionPayload = {
    username,
    ...(uid ? { uid } : {}),
    jti: randomUUID(),
    iat: now,
    exp: now + SESSION_TTL_SECONDS,
  };
  return sealSignedJson(payload);
}

export function verifySessionToken(token: string | undefined): SessionPayload | null {
  const parsed = unsealSignedJson<SessionPayload>(token);
  if (!parsed || !parsed.username || typeof parsed.exp !== 'number') {
    return null;
  }
  if (parsed.uid !== undefined && typeof parsed.uid !== 'string') {
    return null;
  }
  if (parsed.jti !== undefined && typeof parsed.jti !== 'string') {
    return null;
  }
  if (parsed.exp < Math.floor(Date.now() / 1000)) {
    return null;
  }
  return parsed;
}

export async function getServerSession(): Promise<SessionPayload | null> {
  const store = await cookies();
  const token = store.get(SESSION_COOKIE_NAME)?.value;
  const session = verifySessionToken(token);
  if (!session) return null;
  if (session.jti && (await isSessionJtiRevoked(session.jti))) {
    return null;
  }
  // Single source of truth: when a verified Firebase UID is present and PG is
  // configured, resolve the canonical username (30s in-memory TTL cache so
  // parallel API calls on page load do 1 DB query instead of 6+).
  if (session.uid && (process.env.POKOX_PG_URI || process.env.DATABASE_URL)) {
    try {
      const canonical = await resolveCanonicalUsername(session.uid);
      if (canonical) {
        return { ...session, username: canonical };
      }
    } catch {
      // Fall back to verified cookie username if DB lookup temporarily fails
    }
  }
  return session;
}
