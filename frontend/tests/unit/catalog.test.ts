import { afterEach, describe, expect, it, vi } from 'vitest';
import {
  catalogRowToGameEntry,
  findGameByWord,
  isCatalogRow,
  searchGames,
  type CatalogRow,
  type GameEntry,
} from '@/lib/data/catalog';
import { fetchCatalogGames, fetchCatalogState } from '@/lib/data/catalog-server';

const row = (overrides: Partial<CatalogRow>): CatalogRow => ({
  game_id: 'game_bakery',
  live_word: 'bakery',
  title: 'Poko Bakery',
  description: 'A little bakery. A lot to do.',
  category: 'co-op',
  tags: ['Co-op', 'Simulation', 'Baking'],
  platforms: ['Windows', 'Android'],
  ...overrides,
});

const entries: GameEntry[] = [
  catalogRowToGameEntry(row({})),
  catalogRowToGameEntry(
    row({
      game_id: 'game_playground',
      live_word: 'playground',
      title: 'Poko Playground',
      description: 'A physics sandbox.',
      category: 'sandbox',
      tags: ['Sandbox', 'Physics'],
    }),
  ),
];

describe('isCatalogRow', () => {
  it('accepts rows with registry identity', () => {
    expect(isCatalogRow(row({}))).toBe(true);
  });

  it('rejects non-objects and rows missing identity', () => {
    expect(isCatalogRow(null)).toBe(false);
    expect(isCatalogRow([row({})])).toBe(false);
    expect(isCatalogRow({ live_word: 'bakery' })).toBe(false);
    expect(isCatalogRow({ game_id: 'game_bakery' })).toBe(false);
  });
});

describe('catalogRowToGameEntry', () => {
  it('maps registry identity and display metadata', () => {
    const entry = catalogRowToGameEntry(row({}));
    expect(entry.word).toBe('bakery');
    expect(entry.title).toBe('Poko Bakery');
    expect(entry.description).toBe('A little bakery. A lot to do.');
    expect(entry.category).toBe('co-op');
    expect(entry.genre).toBe('Co-op');
    expect(entry.tags).toEqual(['Co-op', 'Simulation', 'Baking']);
    expect(entry.platforms).toEqual(['Windows', 'Android']);
  });

  it('keeps the honest capacity fields: playing stays null', () => {
    expect(catalogRowToGameEntry(row({})).playing).toBeNull();
    expect(catalogRowToGameEntry(row({})).cap).toBe(20);
  });

  it('falls back for missing metadata without inventing activity', () => {
    const entry = catalogRowToGameEntry({ game_id: 'g1', live_word: 'bakery' });
    expect(entry.title).toBe('bakery');
    expect(entry.description).toBe('');
    expect(entry.category).toBe('sandbox');
    expect(entry.tags).toEqual([]);
    expect(entry.platforms).toEqual(['Windows', 'Android']);
  });

  it('tolerates junk metadata shapes', () => {
    const entry = catalogRowToGameEntry(
      row({ title: 42, tags: ['ok', 7, null], platforms: ['Windows', 'Toaster', 'Android'], category: 'mmo' }),
    );
    expect(entry.title).toBe('bakery');
    expect(entry.tags).toEqual(['ok']);
    expect(entry.platforms).toEqual(['Windows', 'Android']);
    expect(entry.category).toBe('sandbox');
  });

  it('prefers the display-name join, then a registry creator, then Unknown creator (D2)', () => {
    const names = new Map([['dev_9', 'Amy Pond']]);
    expect(catalogRowToGameEntry(row({ developer_id: 'dev_9' }), names).creator).toBe('Amy Pond');
    expect(catalogRowToGameEntry(row({ creator: 'Amy', developer_id: 'dev_9' }), names).creator).toBe('Amy Pond');
    expect(catalogRowToGameEntry(row({ creator: 'Amy' })).creator).toBe('Amy');
  });

  it('never renders a raw developer_id as the creator (D2)', () => {
    // The exact defect: registry creator unset, developer_id a raw id.
    expect(catalogRowToGameEntry(row({ developer_id: 'u_devtest02' })).creator).toBe('Unknown creator');
    // A registry creator that merely echoes the id is the same defect.
    expect(catalogRowToGameEntry(row({ creator: 'u_devtest02', developer_id: 'u_devtest02' })).creator).toBe(
      'Unknown creator',
    );
    // No developer_id and no registry creator — no account row can exist.
    expect(catalogRowToGameEntry(row({})).creator).toBe('Unknown creator');
    // A blank display name is not a name.
    expect(catalogRowToGameEntry(row({ developer_id: 'dev_9' }), new Map([['dev_9', '  ']])).creator).toBe(
      'Unknown creator',
    );
  });
});

describe('findGameByWord / searchGames over fetched rows', () => {
  it('finds games by word case-insensitively', () => {
    expect(findGameByWord(entries, 'bakery')?.title).toBe('Poko Bakery');
    expect(findGameByWord(entries, 'PLAYGROUND')?.title).toBe('Poko Playground');
    expect(findGameByWord(entries, 'nonexistent')).toBeUndefined();
  });

  it('filters by query and category', () => {
    expect(searchGames(entries, 'bakery')).toHaveLength(1);
    expect(searchGames(entries, 'physics')).toHaveLength(1);
    expect(searchGames(entries, '')).toHaveLength(2);
    expect(searchGames(entries, '', { category: 'co-op' }).map((g) => g.word)).toEqual(['bakery']);
  });

  it('sorts by title without mutating the source list', () => {
    const sorted = searchGames(entries, '', { sort: 'title' });
    expect(sorted.map((g) => g.word)).toEqual(['bakery', 'playground']);
    expect(entries[0].word).toBe('bakery');
  });
});

describe('fetchCatalogGames (GET /v1/catalog wrapper)', () => {
  const env = { POKOX_CONTROL_URL: 'http://ctrl:8787' };

  afterEach(() => {
    vi.unstubAllGlobals();
    vi.restoreAllMocks();
  });

  function stubFetch(payload: unknown, ok = true, status = 200): ReturnType<typeof vi.fn> {
    const fake = vi.fn().mockResolvedValue({
      ok,
      status,
      json: () => Promise.resolve(payload),
    });
    vi.stubGlobal('fetch', fake);
    return fake;
  }

  it('fetches /v1/catalog and maps rows to GameEntry', async () => {
    const fake = stubFetch({
      games: [row({}), row({ game_id: 'game_playground', live_word: 'playground', category: 'sandbox' })],
    });
    const games = await fetchCatalogGames(env);
    expect(fake).toHaveBeenCalledWith('http://ctrl:8787/v1/catalog', expect.anything());
    expect(games.map((g) => g.word)).toEqual(['bakery', 'playground']);
    expect(games[0].title).toBe('Poko Bakery');
  });

  it('drops malformed rows instead of crashing the page', async () => {
    stubFetch({ games: [row({}), 'not-a-row', { game_id: 'g2' }, null] });
    const games = await fetchCatalogGames(env);
    expect(games).toHaveLength(1);
  });

  it('renders the honest empty state on HTTP failure', async () => {
    stubFetch({ games: [] }, false, 502);
    await expect(fetchCatalogGames(env)).resolves.toEqual([]);
  });

  it('renders the honest empty state on malformed payloads', async () => {
    stubFetch({ unexpected: true });
    await expect(fetchCatalogGames(env)).resolves.toEqual([]);
  });

  it('renders the honest empty state when the control plane is unreachable', async () => {
    vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new Error('ECONNREFUSED')));
    await expect(fetchCatalogGames(env)).resolves.toEqual([]);
  });

  it('never fetches when the control plane is unconfigured', async () => {
    const fake = vi.fn();
    vi.stubGlobal('fetch', fake);
    await expect(fetchCatalogGames({})).resolves.toEqual([]);
    expect(fake).not.toHaveBeenCalled();
  });
});

describe('fetchCatalogState (reachable vs empty)', () => {
  const env = { POKOX_CONTROL_URL: 'http://ctrl:8787' };

  afterEach(() => {
    vi.unstubAllGlobals();
    vi.restoreAllMocks();
  });

  function stubFetch(payload: unknown, ok = true, status = 200): ReturnType<typeof vi.fn> {
    const fake = vi.fn().mockResolvedValue({ ok, status, json: () => Promise.resolve(payload) });
    vi.stubGlobal('fetch', fake);
    return fake;
  }

  it('reports ok with mapped games when the control plane answers', async () => {
    stubFetch({ games: [row({})] });
    const state = await fetchCatalogState(env);
    expect(state.kind).toBe('ok');
    if (state.kind === 'ok') {
      expect(state.games.map((g) => g.word)).toEqual(['bakery']);
    }
  });

  it('reports ok-empty — NOT unreachable — when the catalog has zero games', async () => {
    stubFetch({ games: [] });
    await expect(fetchCatalogState(env)).resolves.toEqual({ kind: 'ok', games: [] });
  });

  it('reports unreachable on network failure', async () => {
    vi.stubGlobal('fetch', vi.fn().mockRejectedValue(new Error('ECONNREFUSED')));
    await expect(fetchCatalogState(env)).resolves.toEqual({ kind: 'unreachable' });
  });

  it('reports unreachable on HTTP failure and on unconfigured URL', async () => {
    stubFetch({}, false, 502);
    await expect(fetchCatalogState(env)).resolves.toEqual({ kind: 'unreachable' });
    await expect(fetchCatalogState({})).resolves.toEqual({ kind: 'unreachable' });
  });

  it('keeps fetchCatalogGames as the plain list over both states', async () => {
    stubFetch({ games: [] });
    await expect(fetchCatalogGames(env)).resolves.toEqual([]);
  });
});
