// OD-5 D3 (T-1) — The portal forward attaches the MACed sub-identity only
// when a player session exists, and never on pure service calls. The
// envelope's verify side is the control plane's backend/workers/control/src/
// sub-identity.ts (mirrored deliberately — the same pattern as
// deriveServiceToken / serviceTokenHeaders).
import { describe, expect, it } from 'vitest';
import { serviceTokenHeaders } from '@/lib/games/ticket';
import {
  SUB_IDENTITY_HEADER,
  buildForwardedSubIdentity,
  deriveSubIdentityKey,
  forwardedPlayerHeaders,
} from '@/lib/server/sub-identity';

const ENV = { POKO_TICKET_SECRET: 'd3_vitest_secret' };
const SESSION = { username: 'jacob', uid: 'fb-uid-123' };

describe('forwardedPlayerHeaders (T-1)', () => {
  it('attaches the MACed sub-identity when a player session exists', () => {
    const headers = forwardedPlayerHeaders(SESSION, ENV, 1_000_000, 'aabbccdd00112233');
    expect(headers[SUB_IDENTITY_HEADER]).toBeDefined();
    // The envelope is a valid MAC over the session's identity.
    const expected = buildForwardedSubIdentity('fb-uid-123', deriveSubIdentityKey('d3_vitest_secret'), 1_000_000, 'aabbccdd00112233');
    expect(headers[SUB_IDENTITY_HEADER]).toBe(expected);
    // It never weakens the service credential.
    expect(headers['x-pokox-service-token']).toEqual(serviceTokenHeaders(ENV)['x-pokox-service-token']);
  });

  it('prefers the Firebase uid over the username when both exist', () => {
    const headers = forwardedPlayerHeaders(SESSION, ENV, 1_000_000, 'aabbccdd00112233');
    expect(headers[SUB_IDENTITY_HEADER]).toBe(
      buildForwardedSubIdentity('fb-uid-123', deriveSubIdentityKey('d3_vitest_secret'), 1_000_000, 'aabbccdd00112233'),
    );
    const legacy = forwardedPlayerHeaders({ username: 'legacy-user' }, ENV, 1_000_000, 'aabbccdd00112233');
    expect(legacy[SUB_IDENTITY_HEADER]).toBe(
      buildForwardedSubIdentity('legacy-user', deriveSubIdentityKey('d3_vitest_secret'), 1_000_000, 'aabbccdd00112233'),
    );
  });

  it('attaches nothing on a pure service call — no session, no sub-identity', () => {
    for (const session of [null, undefined]) {
      const headers = forwardedPlayerHeaders(session, ENV, 1_000_000);
      expect(headers[SUB_IDENTITY_HEADER]).toBeUndefined();
      expect(headers).toEqual(serviceTokenHeaders(ENV));
    }
  });

  it('attaches nothing without a ticket secret — fail-closed either way', () => {
    const bare = forwardedPlayerHeaders(SESSION, {}, 1_000_000);
    expect(bare[SUB_IDENTITY_HEADER]).toBeUndefined();
    expect(bare['x-pokox-service-token']).toBeUndefined();
  });
});

describe('sub-identity envelope mirror (T-1)', () => {
  it('produces envelopes the control-plane verifier would admit (same MAC construction)', () => {
    // Pinned shape: v1.<subB64url>.<tsMs>.<nonce>.<mac-hex> — a drift on
    // either side of the mirror fails here and the pentest suite together.
    const envelope = buildForwardedSubIdentity('fb-uid-123', deriveSubIdentityKey('d3_vitest_secret'), 1_000_000, 'aabbccdd00112233');
    expect(envelope).toMatch(/^v1\.ZmItdWlkLTEyMw\.1000000\.aabbccdd00112233\.[0-9a-f]{64}$/);
  });
});
