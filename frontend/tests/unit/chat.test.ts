import { describe, expect, it } from 'vitest';
import { applyNotice, applyRemote } from '@/lib/chat';

describe('applyRemote', () => {
  it('appends a relayed message from another uid with the raw uid as author', () => {
    const next = applyRemote([], 'u-000000000002', 'Anyone tried co-op yet?', 'u-000000000001');
    expect(next).toHaveLength(1);
    expect(next[0].author).toBe('u-000000000002');
    expect(next[0].text).toBe('Anyone tried co-op yet?');
  });

  it('labels a relay from my own uid as mine (the host echoes every relay)', () => {
    const next = applyRemote([], 'u-000000000001', 'hello from me', 'u-000000000001');
    expect(next[0].author).toBe('You');
    expect(next[0].text).toBe('hello from me');
  });

  it('keys strictly off the host-minted uid (no username guessing)', () => {
    // A different uid that happens to look like mine is still me; a case
    // variant of another uid is still someone else.
    expect(applyRemote([], 'u-000000000001', 'x', 'u-000000000001')[0].author).toBe('You');
    expect(applyRemote([], 'U-000000000002', 'x', 'u-000000000002')[0].author).toBe('U-000000000002');
  });

  it('keeps the existing render shape (id, author, text, at)', () => {
    const next = applyRemote([], 'u-000000000002', 'hi', 'u-000000000001');
    expect(Object.keys(next[0]).sort()).toEqual(['at', 'author', 'id', 'text']);
    expect(next[0].id.length).toBeGreaterThan(0);
    expect(next[0].at).toBe('now');
  });

  it('rejects empty and whitespace-only messages', () => {
    expect(applyRemote([], 'u-000000000002', '', 'u-000000000001')).toEqual([]);
    expect(applyRemote([], 'u-000000000002', '   ', 'u-000000000001')).toEqual([]);
  });

  it('rejects over-256-char messages the host would never relay', () => {
    expect(applyRemote([], 'u-000000000002', 'x'.repeat(257), 'u-000000000001')).toEqual([]);
    expect(applyRemote([], 'u-000000000002', 'x'.repeat(256), 'u-000000000001')).toHaveLength(1);
  });

  it('trims relayed text', () => {
    expect(applyRemote([], 'u-000000000002', '  padded  ', 'u-000000000001')[0].text).toBe('padded');
  });

  it('does not mutate the previous array', () => {
    const current = applyRemote([], 'u-000000000002', 'first', 'u-000000000001');
    const next = applyRemote(current, 'u-000000000003', 'second', 'u-000000000001');
    expect(current).toHaveLength(1);
    expect(next).toHaveLength(2);
  });
});

describe('applyNotice', () => {
  it('appends a system line for connection notices', () => {
    const next = applyNotice([], 'Chat is not connected yet.');
    expect(next[0].author).toBe('system');
    expect(next[0].text).toBe('Chat is not connected yet.');
    expect(next[0].at).toBe('');
  });
});
