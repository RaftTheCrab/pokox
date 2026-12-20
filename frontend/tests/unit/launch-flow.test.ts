import { afterEach, describe, expect, it, vi } from 'vitest';
import { requestLaunchHandle } from '@/lib/games/launch-flow';

const HANDLE = 'c'.repeat(64);

function fetchReply(status: number, payload: unknown): typeof fetch {
  return vi.fn().mockResolvedValue({
    ok: status >= 200 && status < 300,
    status,
    json: () => Promise.resolve(payload),
  }) as unknown as typeof fetch;
}

afterEach(() => {
  vi.restoreAllMocks();
});

describe('requestLaunchHandle (Play click flow, OD-3 D3-portal)', () => {
  it('calls /api/play/ticket with the word and builds the deep link on success', async () => {
    const fake = vi.fn().mockResolvedValue({
      ok: true,
      status: 200,
      json: () => Promise.resolve({ handle: HANDLE }),
    });
    const outcome = await requestLaunchHandle('bakery', fake as unknown as typeof fetch);
    expect(fake).toHaveBeenCalledWith(
      '/api/play/ticket',
      expect.objectContaining({ method: 'POST', body: JSON.stringify({ word: 'bakery' }) }),
    );
    expect(outcome).toEqual({ kind: 'launched', handle: HANDLE, deepLink: `pokox://play/bakery?handle=${HANDLE}` });
  });

  it('keeps the signed-out 401 path', async () => {
    const outcome = await requestLaunchHandle('bakery', fetchReply(401, { error: 'Please sign in first.' }));
    expect(outcome).toEqual({ kind: 'signed-out' });
  });

  it('surfaces the route refusal messages (no slots, not configured, unknown word)', async () => {
    const noSlots = await requestLaunchHandle(
      'bakery',
      fetchReply(503, { error: 'No game slots are available right now.' }),
    );
    expect(noSlots).toEqual({ kind: 'refused', message: 'No game slots are available right now.' });

    const unconfigured = await requestLaunchHandle(
      'bakery',
      fetchReply(503, { error: 'Launch service is not configured.' }),
    );
    expect(unconfigured).toEqual({ kind: 'refused', message: 'Launch service is not configured.' });

    const unknownWord = await requestLaunchHandle('bakery', fetchReply(404, { error: 'Game not found in catalog.' }));
    expect(unknownWord).toEqual({ kind: 'refused', message: 'Game not found in catalog.' });
  });

  it('fails on network errors and malformed payloads', async () => {
    const network = await requestLaunchHandle(
      'bakery',
      vi.fn().mockRejectedValue(new Error('offline')) as unknown as typeof fetch,
    );
    expect(network.kind).toBe('failed');

    const malformed = await requestLaunchHandle('bakery', fetchReply(200, { handle: 'short' }));
    expect(malformed.kind).toBe('failed');
  });
});
