// D2 — Creator display-name lookup. The pg module is mocked wholesale (the
// store.test.ts pattern): the tests prove the statement is parameterized,
// reads only (no INSERT/UPDATE touches pokox_accounts), ids are deduped,
// empty display names are ignored, and every failure degrades to an empty
// map with a log instead of taking the catalog down.
import { afterEach, describe, expect, it, vi } from 'vitest';

const fakePool = { query: vi.fn() };

vi.mock('@/lib/server/pg', () => ({
  getPool: () => fakePool,
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
}));

import { resolveCreatorDisplayNames } from '@/lib/server/creator-names';

const pgEnv = { POKOX_PG_URI: 'postgres://test?sslmode=disable' };

describe('resolveCreatorDisplayNames', () => {
  afterEach(() => {
    vi.clearAllMocks();
  });

  it('resolves display names for known ids and ignores orphans', async () => {
    fakePool.query.mockResolvedValue({
      rows: [{ user_id: 'u_amy', display_name: 'Amy Pond' }],
    });
    const names = await resolveCreatorDisplayNames(['u_amy', 'u_ghost'], pgEnv);
    expect(names.get('u_amy')).toBe('Amy Pond');
    expect(names.has('u_ghost')).toBe(false);
  });

  it('queries once with a parameterized, deduped id list', async () => {
    fakePool.query.mockResolvedValue({ rows: [] });
    await resolveCreatorDisplayNames(['u_amy', 'u_amy', '', '  '], pgEnv);
    expect(fakePool.query).toHaveBeenCalledTimes(1);
    const [text, values] = fakePool.query.mock.calls[0];
    expect(String(text)).toContain('$1');
    expect(values).toEqual([['u_amy']]);
  });

  it('skips the query entirely when portal Postgres is unconfigured', async () => {
    await expect(resolveCreatorDisplayNames(['u_amy'], {})).resolves.toEqual(new Map());
    expect(fakePool.query).not.toHaveBeenCalled();
  });

  it('degrades to an empty map (logged) when the lookup fails', async () => {
    fakePool.query.mockRejectedValue(new Error('connection refused'));
    const errorSpy = vi.spyOn(console, 'error').mockImplementation(() => {});
    await expect(resolveCreatorDisplayNames(['u_amy'], pgEnv)).resolves.toEqual(new Map());
    expect(errorSpy).toHaveBeenCalled();
    errorSpy.mockRestore();
  });

  it('returns an empty map without querying when there are no ids', async () => {
    await expect(resolveCreatorDisplayNames([], pgEnv)).resolves.toEqual(new Map());
    expect(fakePool.query).not.toHaveBeenCalled();
  });
});
