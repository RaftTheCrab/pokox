import { describe, expect, it } from 'vitest';
import { LaunchHandleStore, type LaunchHandleEntry } from '@/lib/games/launch-handle-store';
import type { LaunchTicket } from '@/lib/games/ticket';

const ticket: LaunchTicket = {
  session_id: 'sess_abc123',
  slot_id: 'slot_1',
  game_id: 'game_bakery',
  host_addr: '127.0.0.1',
  ws_port: 7778,
  mac: 'deadbeefdeadbeef',
  expires_at: 1_700_000_030,
};

const entry = (uid = 'amy'): LaunchHandleEntry => ({
  ticket,
  game_id: 'game_bakery',
  word: 'bakery',
  portal_uid: uid,
});

describe('LaunchHandleStore (OD-3 D3-portal)', () => {
  it('mints a 64-hex-character handle and consumes it exactly once', () => {
    const store = new LaunchHandleStore();
    const handle = store.mint(entry());
    expect(handle).toMatch(/^[0-9a-f]{64}$/);
    expect(store.consume(handle)).toMatchObject({ ticket, game_id: 'game_bakery', word: 'bakery', portal_uid: 'amy' });
    expect(store.consume(handle)).toBeNull();
  });

  it('mints distinct handles per call', () => {
    const store = new LaunchHandleStore();
    expect(store.mint(entry('amy'))).not.toBe(store.mint(entry('ben')));
  });

  it('reads unknown handles as absent', () => {
    const store = new LaunchHandleStore();
    expect(store.consume('f'.repeat(64))).toBeNull();
  });

  it('expires handles after the TTL and prunes on write', () => {
    let nowSec = 1_000_000;
    const store = new LaunchHandleStore(60, () => nowSec);
    const handle = store.mint(entry());
    nowSec += 61;
    expect(store.consume(handle)).toBeNull();
    expect(store.mint(entry())).toMatch(/^[0-9a-f]{64}$/);
  });

  it('keeps handles alive within the TTL', () => {
    let nowSec = 1_000_000;
    const store = new LaunchHandleStore(60, () => nowSec);
    const handle = store.mint(entry());
    nowSec += 60;
    expect(store.consume(handle)).not.toBeNull();
  });
});
