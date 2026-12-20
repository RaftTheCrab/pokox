import { cookies } from 'next/headers';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';

export const SESSION_COOKIE_NAME = 'pokox_session';
const SESSION_TTL_SECONDS = 60 * 60 * 24 * 7;

export interface SessionPayload {
  username: string;
  /** The Firebase uid (claims.sub) of the verified identity, when the session was minted after OD-3. */
  uid?: string;
  iat: number;
  exp: number;
}

export function createSessionToken(username: string, uid?: string): string {
  const now = Math.floor(Date.now() / 1000);
  const payload: SessionPayload = {
    username,
    ...(uid ? { uid } : {}),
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
  if (parsed.exp < Math.floor(Date.now() / 1000)) {
    return null;
  }
  return parsed;
}

export async function getServerSession(): Promise<SessionPayload | null> {
  const store = await cookies();
  const token = store.get(SESSION_COOKIE_NAME)?.value;
  return verifySessionToken(token);
}
