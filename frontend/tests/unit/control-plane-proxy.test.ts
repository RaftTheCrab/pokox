import { afterEach, describe, expect, it, vi } from 'vitest';
import { forwardToControlPlane } from '@/lib/server/control-plane-proxy';

describe('forwardToControlPlane', () => {
  const origUrl = process.env.POKOX_CONTROL_URL;
  const origSecret = process.env.POKO_TICKET_SECRET;

  afterEach(() => {
    vi.restoreAllMocks();
    if (origUrl === undefined) delete process.env.POKOX_CONTROL_URL;
    else process.env.POKOX_CONTROL_URL = origUrl;
    if (origSecret === undefined) delete process.env.POKO_TICKET_SECRET;
    else process.env.POKO_TICKET_SECRET = origSecret;
  });

  it('returns 503 when POKOX_CONTROL_URL is not configured', async () => {
    delete process.env.POKOX_CONTROL_URL;
    const res = await forwardToControlPlane('/v1/wallet/u-1');
    expect(res).toEqual({
      ok: false,
      status: 503,
      error: 'Control plane is not configured.',
    });
  });

  it('stamps x-pokox-surface: web and returns upstream JSON on 200', async () => {
    process.env.POKOX_CONTROL_URL = 'http://127.0.0.1:8787';
    process.env.POKO_TICKET_SECRET = 'test_secret';

    const fetchMock = vi.spyOn(globalThis, 'fetch').mockResolvedValueOnce(
      new Response(JSON.stringify({ user_id: 'u-1', balance_pokoins: 100 }), {
        status: 200,
        headers: { 'content-type': 'application/json' },
      }),
    );

    const res = await forwardToControlPlane<{ balance_pokoins: number }>('/v1/wallet/u-1');
    expect(res.ok).toBe(true);
    if (res.ok) expect(res.data.balance_pokoins).toBe(100);

    const [, init] = fetchMock.mock.calls[0];
    const headers = init?.headers as Record<string, string>;
    expect(headers['x-pokox-surface']).toBe('web');
    expect(headers['x-pokox-service-token']).toBeTruthy();
  });

  it('surfaces upstream error status and message on non-2xx', async () => {
    process.env.POKOX_CONTROL_URL = 'http://127.0.0.1:8787';
    vi.spyOn(globalThis, 'fetch').mockResolvedValueOnce(
      new Response(JSON.stringify({ error: 'surface_forbidden' }), {
        status: 403,
        headers: { 'content-type': 'application/json' },
      }),
    );

    const res = await forwardToControlPlane('/v1/tickets/exchange', { method: 'POST', body: {} });
    expect(res).toEqual({
      ok: false,
      status: 403,
      error: 'surface_forbidden',
    });
  });
});
