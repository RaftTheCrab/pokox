import { describe, expect, it } from 'vitest';
import { sealSignedJson, unsealSignedJson } from '@/lib/auth/signed-cookie';
import { isSameOriginRequest } from '@/lib/security/csrf';

describe('signed-cookie HMAC integrity', () => {
  it('seals and unseals valid payloads', () => {
    const token = sealSignedJson({ balance: 250, user: 'PlayerOne' });
    expect(unsealSignedJson<{ balance: number; user: string }>(token)).toEqual({
      balance: 250,
      user: 'PlayerOne',
    });
  });

  it('rejects tampered payloads or invalid signatures', () => {
    const token = sealSignedJson({ balance: 250 });
    const [, sig] = token.split('.');
    const forgedPayload = Buffer.from(JSON.stringify({ balance: 999999 })).toString('base64url');
    expect(unsealSignedJson(`${forgedPayload}.${sig}`)).toBeNull();
    expect(unsealSignedJson('invalid-token')).toBeNull();
  });
});

describe('CSRF same-origin guard', () => {
  it('allows matching Origin and Host', () => {
    const req = new Request('http://localhost:3000/api/player/inventory', {
      method: 'POST',
      headers: {
        origin: 'http://localhost:3000',
        host: 'localhost:3000',
      },
    });
    expect(isSameOriginRequest(req)).toBe(true);
  });

  it('blocks cross-origin POST requests', () => {
    const req = new Request('http://localhost:3000/api/player/inventory', {
      method: 'POST',
      headers: {
        origin: 'https://evil.example',
        host: 'localhost:3000',
      },
    });
    expect(isSameOriginRequest(req)).toBe(false);
  });

  // P6 D5 (wave row 9 / P1-4): a sibling subdomain is not this origin. A
  // hostile page on a same-site subdomain must not ride the portal's cookies.
  it('blocks same-site (sibling-subdomain) fetches with no Origin', () => {
    const req = new Request('http://localhost:3000/api/player/inventory', {
      method: 'POST',
      headers: { 'sec-fetch-site': 'same-site', host: 'localhost:3000' },
    });
    expect(isSameOriginRequest(req)).toBe(false);
  });

  it('still admits same-origin fetch-site and non-browser clients with neither header', () => {
    const sameOrigin = new Request('http://localhost:3000/api/player/inventory', {
      method: 'POST',
      headers: { 'sec-fetch-site': 'same-origin', host: 'localhost:3000' },
    });
    expect(isSameOriginRequest(sameOrigin)).toBe(true);
    // Non-browser clients (curl, scripts) send neither header; they are not
    // a CSRF vector. The pre-2020-browser residual is in the wave report.
    const bare = new Request('http://localhost:3000/api/player/inventory', {
      method: 'POST',
      headers: { host: 'localhost:3000' },
    });
    expect(isSameOriginRequest(bare)).toBe(true);
  });
});
