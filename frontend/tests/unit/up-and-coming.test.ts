// OD-1 D6 — Up-and-Coming data API. The pg module is mocked wholesale
// (feedback-store.test.ts pattern) and the control-plane catalog is stubbed at
// fetch level: with real feedback data the carousel ordering differs from the
// catalog (grid) ordering, without it the row is honestly absent — never a
// fabricated ranking.
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';

interface RecordedQuery {
  text: string;
  values: unknown[];
}

let queries: RecordedQuery[];
let velocityRows: { game_id: string; recent_likes: unknown }[];
let failNextQuery: Error | null;

const fakeQuery = vi.fn(async (text: unknown, values?: unknown[]) => {
  const q = { text: String(text), values: values ?? [] };
  queries.push(q);
  if (failNextQuery) {
    const error = failNextQuery;
    failNextQuery = null;
    throw error;
  }
  if (/make_interval/.test(q.text)) {
    return { rows: velocityRows, rowCount: velocityRows.length };
  }
  // readLikePcts and creator-name lookups read the same fake pool; they have
  // no scripted data in these tests.
  return { rows: [], rowCount: 0 };
});

vi.mock('@/lib/server/pg', () => ({
  getPool: () => ({ query: fakeQuery }),
  ensureSchema: async () => undefined,
  resetPoolForTests: () => undefined,
  withFreshRead: async <T,>(fn: (c: { query: typeof fakeQuery }) => Promise<T>) =>
    fn({ query: fakeQuery }),
}));

import { fetchCatalogGames, fetchUpAndComingGames } from '@/lib/data/catalog-server';
import { readRecentLikeCounts } from '@/lib/server/feedback-store';
import type { CatalogRow, GameEntry } from '@/lib/data/catalog';

const catalogRow = (word: string): CatalogRow => ({
  game_id: `game_${word}`,
  live_word: word,
  title: `Poko ${word}`,
});

async function stubCatalog(words: string[]): Promise<GameEntry[]> {
  vi.stubEnv('POKOX_CONTROL_URL', 'http://ctrl:8787');
  vi.stubGlobal('fetch', vi.fn().mockResolvedValue({
    ok: true,
    status: 200,
    json: () => Promise.resolve({ games: words.map(catalogRow) }),
  }));
  return fetchCatalogGames();
}

beforeEach(() => {
  queries = [];
  velocityRows = [];
  failNextQuery = null;
  fakeQuery.mockClear();
});

describe('fetchUpAndComingGames — carousel ordering vs grid ordering', () => {
  afterEach(() => {
    vi.unstubAllGlobals();
    vi.unstubAllEnvs();
  });

  it('orders by recent like velocity, differing from the grid order, when feedback exists', async () => {
    // Grid order is the catalog order: bakery, playground, arcade.
    const games = await stubCatalog(['bakery', 'playground', 'arcade']);
    velocityRows = [
      { game_id: 'arcade', recent_likes: '9' },
      { game_id: 'bakery', recent_likes: '2' },
      { game_id: 'playground', recent_likes: '5' },
    ];

    const upAndComing = await fetchUpAndComingGames(games);

    expect(upAndComing.map((g) => g.word)).toEqual(['arcade', 'playground', 'bakery']);
    // The two orderings are genuinely different — the D6 acceptance split.
    const gridOrder = games.map((g) => g.word);
    expect(upAndComing.map((g) => g.word)).not.toEqual(gridOrder);
  });

  it('excludes games with no recent likes from the ranking', async () => {
    const games = await stubCatalog(['bakery', 'playground', 'arcade']);
    velocityRows = [{ game_id: 'playground', recent_likes: '3' }];

    const upAndComing = await fetchUpAndComingGames(games);

    expect(upAndComing.map((g) => g.word)).toEqual(['playground']);
  });

  it('returns nothing when no game has recent likes — never a fabricated ranking', async () => {
    const games = await stubCatalog(['bakery', 'playground']);
    velocityRows = [];

    expect(await fetchUpAndComingGames(games)).toEqual([]);
  });

  it('degrades to nothing on a store failure instead of throwing', async () => {
    const games = await stubCatalog(['bakery', 'playground']);
    failNextQuery = new Error('pool unavailable');

    expect(await fetchUpAndComingGames(games)).toEqual([]);
  });

  it('is empty for an empty catalog without touching the store', async () => {
    const upAndComing = await fetchUpAndComingGames([]);
    expect(upAndComing).toEqual([]);
    expect(fakeQuery).not.toHaveBeenCalled();
  });
});

describe('readRecentLikeCounts — windowed velocity read', () => {
  afterEach(() => {
    vi.unstubAllGlobals();
    vi.unstubAllEnvs();
  });

  it('filters on the created_at window with parameterized binds', async () => {
    velocityRows = [{ game_id: 'bakery', recent_likes: '4' }];

    const counts = await readRecentLikeCounts(['bakery', 'arcade']);

    expect(counts.get('bakery')).toBe(4);
    expect(counts.has('arcade')).toBe(false); // absent, not zero-fabricated
    const velocityQuery = queries.find((q) => /make_interval/.test(q.text));
    expect(velocityQuery).toBeDefined();
    expect(velocityQuery?.text).toContain('value = 1');
    expect(velocityQuery?.text).toContain('game_id = ANY($2)');
    expect(velocityQuery?.values[0]).toBe(7); // default 7-day window
    expect(velocityQuery?.values[1]).toEqual(['bakery', 'arcade']);
  });

  it('skips the store entirely for an empty game list', async () => {
    expect(await readRecentLikeCounts([])).toEqual(new Map());
    expect(fakeQuery).not.toHaveBeenCalled();
  });
});
