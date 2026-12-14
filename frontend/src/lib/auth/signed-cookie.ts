import { createHmac, timingSafeEqual } from 'node:crypto';

function getSigningSecret(): string {
  const secret = process.env.POKOX_SESSION_SECRET;
  if (secret && secret.length >= 16) {
    return secret;
  }
  if (process.env.NODE_ENV === 'production') {
    throw new Error('POKOX_SESSION_SECRET must be set in production');
  }
  return 'pokox-local-dev-session-secret-change-me';
}

function signEncoded(encoded: string): string {
  return createHmac('sha256', getSigningSecret()).update(encoded).digest('base64url');
}

export function sealSignedJson<T>(payload: T): string {
  const encoded = Buffer.from(JSON.stringify(payload), 'utf8').toString('base64url');
  return `${encoded}.${signEncoded(encoded)}`;
}

export function unsealSignedJson<T>(token: string | undefined): T | null {
  if (!token) return null;
  const dot = token.indexOf('.');
  if (dot <= 0) return null;

  const encoded = token.slice(0, dot);
  const sig = token.slice(dot + 1);
  if (!encoded || !sig) return null;

  const expected = signEncoded(encoded);
  const sigBuf = Buffer.from(sig);
  const expBuf = Buffer.from(expected);
  if (sigBuf.length !== expBuf.length || !timingSafeEqual(sigBuf, expBuf)) {
    return null;
  }

  try {
    return JSON.parse(Buffer.from(encoded, 'base64url').toString('utf8')) as T;
  } catch {
    return null;
  }
}
