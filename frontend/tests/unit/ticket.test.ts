import { describe, expect, it } from 'vitest';
import { createHmac } from 'node:crypto';
import {
  buildMatchmakeBody,
  buildTicketsStoreBody,
  controlPlaneBaseUrl,
  isLaunchTicket,
  LAUNCH_TICKET_FIELDS,
  serviceTokenHeaders,
  type LaunchTicket,
} from '@/lib/games/ticket';

const validTicket: LaunchTicket = {
  session_id: 'sess_abc123',
  slot_id: 'slot_1',
  game_id: 'poko-arena',
  host_addr: '127.0.0.1',
  ws_port: 7778,
  mac: 'deadbeefdeadbeef',
  expires_at: 1_700_000_030,
};

describe('isLaunchTicket (ticket passthrough shape)', () => {
  it('accepts a well-formed matchmake response', () => {
    expect(isLaunchTicket(validTicket)).toBe(true);
  });

  it('accepts the full control-plane payload including non-required extras', () => {
    // The worker also returns issued_at, udp_port, word_key; the guard only
    // asserts the fields the browser needs, so passthrough stays forward-compatible.
    expect(isLaunchTicket({ ...validTicket, issued_at: 1_700_000_000, udp_port: 7777 })).toBe(true);
  });

  it('rejects missing or mistyped required fields', () => {
    for (const key of LAUNCH_TICKET_FIELDS) {
      const broken = { ...validTicket } as Record<string, unknown>;
      delete broken[key];
      expect(isLaunchTicket(broken), `missing ${key}`).toBe(false);
    }
    expect(isLaunchTicket({ ...validTicket, ws_port: '7778' })).toBe(false);
    expect(isLaunchTicket({ ...validTicket, session_id: '' })).toBe(false);
  });

  it('rejects non-objects', () => {
    expect(isLaunchTicket(null)).toBe(false);
    expect(isLaunchTicket('ticket')).toBe(false);
    expect(isLaunchTicket([validTicket])).toBe(false);
    expect(isLaunchTicket(undefined)).toBe(false);
  });
});

describe('controlPlaneBaseUrl', () => {
  it('reads the server-only POKOX_CONTROL_URL env', () => {
    expect(controlPlaneBaseUrl({ POKOX_CONTROL_URL: 'http://127.0.0.1:8787' })).toBe(
      'http://127.0.0.1:8787',
    );
  });

  it('trims whitespace and a trailing slash', () => {
    expect(controlPlaneBaseUrl({ POKOX_CONTROL_URL: '  http://ctrl:8787/  ' })).toBe('http://ctrl:8787');
  });

  it('returns null when unset or blank (never a client-visible default)', () => {
    expect(controlPlaneBaseUrl({})).toBeNull();
    expect(controlPlaneBaseUrl({ POKOX_CONTROL_URL: '   ' })).toBeNull();
  });
});

describe('buildMatchmakeBody', () => {
  it('sends game_id and word_key only', () => {
    expect(buildMatchmakeBody('poko-arena', 'aa11')).toEqual({
      game_id: 'poko-arena',
      word_key: 'aa11',
    });
  });
});

describe('buildTicketsStoreBody (OD-3 D3, PR #36 contract)', () => {
  it('binds the handle, word and portal uid to the full matchmake ticket', () => {
    const handle = 'a'.repeat(64);
    expect(buildTicketsStoreBody(handle, 'bakery', 'firebase-uid-1', validTicket)).toEqual({
      handle,
      word: 'bakery',
      portal_uid: 'firebase-uid-1',
      ticket: validTicket,
    });
  });
});

describe('serviceTokenHeaders (OD-2 D1)', () => {
  // The control plane derives the same token from the same secret
  // (backend/workers/control/src/auth.ts deriveServiceToken) — this is the
  // cross-check that both ends agree on the derivation.
  const expectedToken = (secret: string) =>
    createHmac('sha256', secret).update('pokox-control-plane v1').digest('hex');

  it('derives the HMAC service token the control plane expects', () => {
    expect(serviceTokenHeaders({ POKO_TICKET_SECRET: 'shared_secret' })).toEqual({
      'x-pokox-service-token': expectedToken('shared_secret'),
    });
  });

  it('trims the secret before deriving', () => {
    expect(serviceTokenHeaders({ POKO_TICKET_SECRET: '  shared_secret  ' })).toEqual({
      'x-pokox-service-token': expectedToken('shared_secret'),
    });
  });

  it('sends no header when the secret is unset or blank (fail-closed)', () => {
    expect(serviceTokenHeaders({})).toEqual({});
    expect(serviceTokenHeaders({ POKO_TICKET_SECRET: '   ' })).toEqual({});
  });
});
