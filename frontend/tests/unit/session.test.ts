import { describe, expect, it } from 'vitest';
import { createSessionToken, verifySessionToken } from '@/lib/auth/session';

describe('session gate helpers', () => {
  it('round-trips a fresh session token', () => {
    const token = createSessionToken('Mysti');
    const session = verifySessionToken(token);
    expect(session).not.toBeNull();
    expect(session?.username).toBe('Mysti');
    expect(typeof session?.exp).toBe('number');
  });

  it('rejects a tampered token', () => {
    const token = createSessionToken('Mysti');
    const forged = `${token.slice(0, -2)}xx`;
    expect(verifySessionToken(forged)).toBeNull();
  });

  it('rejects an expired token', () => {
    const token = createSessionToken('Mysti');
    const [payload, sig] = token.split('.');
    const decoded = JSON.parse(Buffer.from(payload, 'base64url').toString('utf8')) as {
      username: string;
      iat: number;
      exp: number;
    };
    const expired = Buffer.from(
      JSON.stringify({ ...decoded, exp: Math.floor(Date.now() / 1000) - 1 }),
    ).toString('base64url');
    expect(verifySessionToken(`${expired}.${sig}`)).toBeNull();
  });

  it('rejects missing tokens', () => {
    expect(verifySessionToken(undefined)).toBeNull();
  });
});
