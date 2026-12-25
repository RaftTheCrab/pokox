// D2 — Games list API creator enrichment. The GET /api/games handler is
// exercised with the pg boundary mocked (store.test.ts pattern) and the
// control-plane catalog stubbed at fetch level: a known developer_id renders
// its pokox_accounts.display_name, an orphaned id renders the honest
// "Unknown creator" fallback, and the raw id never leaks through.
import { afterEach, describe, expect, it, vi } from 'vitest';

const fakePool = { query: vi.fn() };

vi.mock('@/lib/server/pg', () => ({
  getPool: () => fakePool,
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
}));

import { GET } from '@/app/api/games/route';
import type { CatalogRow } from '@/lib/data/catalog';

const catalogRow = (overrides: Partial<CatalogRow>): CatalogRow => ({
  game_id: 'game_bakery',
  live_word: 'bakery',
  title: 'Poko Bakery',
  ...overrides,
});

describe('GET /api/games — creator display names (D2)', () => {
  afterEach(() => {
    vi.unstubAllGlobals();
    vi.unstubAllEnvs();
    vi.clearAllMocks();
  });

  it('joins display names by developer_id; orphaned ids fall back honestly', async () => {
    vi.stubEnv('POKOX_CONTROL_URL', 'http://ctrl:8787');
    vi.stubEnv('POKOX_PG_URI', 'postgres://test?sslmode=disable');
    vi.stubGlobal(
      'fetch',
      vi.fn().mockResolvedValue({
        ok: true,
        status: 200,
        json: () =>
          Promise.resolve({
            games: [
              catalogRow({ game_id: 'game_bakery', live_word: 'bakery', developer_id: 'u_amy' }),
              catalogRow({ game_id: 'game_ghost', live_word: 'ghost', developer_id: 'u_ghost' }),
            ],
          }),
      }),
    );
    fakePool.query.mockResolvedValue({
      rows: [{ user_id: 'u_amy', display_name: 'Amy Pond' }],
    });

    const res = await GET(new Request('http://localhost/api/games'));
    expect(res.status).toBe(200);
    const body = await res.json();
    const bakery = body.games.find((game: { word: string }) => game.word === 'bakery');
    const ghost = body.games.find((game: { word: string }) => game.word === 'ghost');
    expect(bakery.creator).toBe('Amy Pond');
    expect(ghost.creator).toBe('Unknown creator');
    expect(JSON.stringify(body)).not.toContain('u_amy');
    expect(JSON.stringify(body)).not.toContain('u_ghost');
  });

  it('keeps the catalog reachable when the display-name lookup fails', async () => {
    vi.stubEnv('POKOX_CONTROL_URL', 'http://ctrl:8787');
    vi.stubEnv('POKOX_PG_URI', 'postgres://test?sslmode=disable');
    vi.stubGlobal(
      'fetch',
      vi.fn().mockResolvedValue({
        ok: true,
        status: 200,
        json: () =>
          Promise.resolve({
            games: [catalogRow({ developer_id: 'u_amy' })],
          }),
      }),
    );
    fakePool.query.mockRejectedValue(new Error('connection refused'));
    const errorSpy = vi.spyOn(console, 'error').mockImplementation(() => {});

    const res = await GET(new Request('http://localhost/api/games?q=bakery'));
    const body = await res.json();
    expect(body.games[0].creator).toBe('Unknown creator');
    expect(errorSpy).toHaveBeenCalled();
    errorSpy.mockRestore();
  });
});
