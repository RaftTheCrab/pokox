import { beforeEach, describe, expect, it } from 'vitest';
import { createSessionToken, verifySessionToken } from '@/lib/auth/session';
import {
  isSessionJtiRevoked,
  resetSessionRevocationsForTests,
  revokeSessionJti,
} from '@/lib/server/session-revocation';

describe('server-side session revocation', () => {
  beforeEach(() => {
    delete process.env.POKOX_PG_URI;
    resetSessionRevocationsForTests();
  });

  it('mints a unique jti on every session token', () => {
    const a = verifySessionToken(createSessionToken('alice', 'uid_a'));
    const b = verifySessionToken(createSessionToken('alice', 'uid_a'));
    expect(a?.jti).toBeTruthy();
    expect(b?.jti).toBeTruthy();
    expect(a?.jti).not.toBe(b?.jti);
  });

  it('revokes only the targeted session jti', async () => {
    const alice = verifySessionToken(createSessionToken('alice', 'uid_a'))!;
    const bob = verifySessionToken(createSessionToken('bob', 'uid_b'))!;

    await revokeSessionJti(alice.jti!, alice.exp);

    expect(await isSessionJtiRevoked(alice.jti)).toBe(true);
    expect(await isSessionJtiRevoked(bob.jti)).toBe(false);
  });
});
