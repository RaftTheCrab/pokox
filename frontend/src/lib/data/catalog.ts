export type GameCategory =
  | 'co-op'
  | 'sandbox'
  | 'obby'
  | 'roleplay'
  | 'tycoon'
  | 'action'
  | 'simulator';
export type CatalogSort = 'featured' | 'title';

export interface GameEntry {
  word: string;
  title: string;
  creator: string;
  description: string;
  genre: string;
  category: GameCategory;
  tags: string[];
  /** Null until live capacity data is connected. Never infer activity from fixtures. */
  playing: number | null;
  cap: number;
  platforms: ('Windows' | 'Android')[];
  offlineSupported: boolean;
  /**
   * Real like-% aggregate from portal.game_feedback (likes ÷ total votes).
   * Absent or null when no votes exist — the badge hides, never a fabricated
   * number. Set by the catalog overlay in catalog-server.ts, not by
   * catalogRowToGameEntry.
   */
  likePct?: number | null;
  /** Rendered on the detail page only when a game actually defines links. */
  socialLinks?: { label: string; href: string }[];
}

/**
 * Wire shape of a GET /v1/catalog row (OD-3 D1): the registry identity
 * (game_id + live_word) plus the display metadata columns. Unknown extras
 * are allowed so the portal stays forward-compatible with registry growth.
 */
export interface CatalogRow {
  game_id: string;
  live_word: string;
  title?: unknown;
  description?: unknown;
  artwork_cid?: unknown;
  category?: unknown;
  tags?: unknown;
  platforms?: unknown;
  creator?: unknown;
  developer_id?: unknown;
}

export function isCatalogRow(value: unknown): value is CatalogRow {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) return false;
  const row = value as Record<string, unknown>;
  return typeof row.game_id === 'string' && row.game_id.length > 0 && typeof row.live_word === 'string';
}

const DEFAULT_SLOT_CAP = 20;

const CATEGORY_GENRE: Record<GameCategory, string> = {
  'co-op': 'Co-op',
  sandbox: 'Sandbox',
  obby: 'Obby',
  roleplay: 'Roleplay',
  tycoon: 'Tycoon',
  action: 'Action',
  simulator: 'Simulator',
};

function optionalString(value: unknown): string | undefined {
  return typeof value === 'string' && value.trim().length > 0 ? value.trim() : undefined;
}

function stringList(value: unknown): string[] {
  return Array.isArray(value) ? value.filter((item): item is string => typeof item === 'string') : [];
}

function platformList(value: unknown): GameEntry['platforms'] {
  const platforms = stringList(value).filter(
    (item): item is GameEntry['platforms'][number] => item === 'Windows' || item === 'Android',
  );
  return platforms.length > 0 ? [...new Set(platforms)] : ['Windows', 'Android'];
}

/**
 * Maps a registry catalog row to the portal's GameEntry. The catalog filter
 * vocabulary is the fixed category list below; a registry row tagged with
 * anything else reads as Sandbox until the UI grows a category.
 *
 * `creatorNames` carries display_name lookups keyed by developer_id (D2):
 * the portal resolves them from pokox_accounts so cards never show a raw
 * developer id. "Unknown creator" is the honest fallback when no account
 * row exists — never a UUID, never an invented name.
 */
export function catalogRowToGameEntry(
  row: CatalogRow,
  creatorNames?: ReadonlyMap<string, string>,
): GameEntry {
  const rawCategory = typeof row.category === 'string' ? row.category.trim().toLowerCase() : '';
  const category: GameCategory = rawCategory in CATEGORY_GENRE ? (rawCategory as GameCategory) : 'sandbox';
  const developerId = optionalString(row.developer_id);
  // The pokox_accounts display-name join is the primary source (D2 spec);
  // a publish-time registry creator is the next-best fallback — unless it
  // merely echoes the raw developer_id, the exact defect D2 removes.
  const registryCreator = optionalString(row.creator);
  const joinedCreator = developerId ? creatorNames?.get(developerId) : undefined;
  const creator =
    (joinedCreator && joinedCreator.trim().length > 0 ? joinedCreator : undefined) ??
    (registryCreator && registryCreator !== developerId ? registryCreator : undefined) ??
    'Unknown creator';
  return {
    word: row.live_word,
    title: optionalString(row.title) ?? row.live_word,
    creator,
    description: optionalString(row.description) ?? '',
    genre: CATEGORY_GENRE[category],
    category,
    tags: stringList(row.tags),
    playing: null,
    cap: DEFAULT_SLOT_CAP,
    platforms: platformList(row.platforms),
    offlineSupported: true,
  };
}

export const CATALOG_CATEGORIES = [
  { value: 'all', label: 'All' },
  { value: 'obby', label: 'Obby' },
  { value: 'roleplay', label: 'Roleplay' },
  { value: 'tycoon', label: 'Tycoon' },
  { value: 'action', label: 'Action' },
  { value: 'simulator', label: 'Simulator' },
] as const;

export type CatalogCategory = (typeof CATALOG_CATEGORIES)[number]['value'];

export function normalizeCategory(value: string): CatalogCategory {
  return CATALOG_CATEGORIES.find((category) => category.value === value)?.value ?? 'all';
}

export function normalizeSort(value: string): CatalogSort {
  return value === 'title' ? 'title' : 'featured';
}

export function findGameByWord(games: readonly GameEntry[], word: string): GameEntry | undefined {
  return games.find((game) => game.word.toLowerCase() === word.toLowerCase());
}

export function searchGames(
  games: readonly GameEntry[],
  query: string,
  options: { category?: GameCategory | 'all'; sort?: CatalogSort } = {},
): GameEntry[] {
  const q = query.trim().toLowerCase();
  const matches = games.filter((game) => {
    const matchesQuery = !q || [game.title, game.word, game.genre, game.creator, game.description, ...game.tags]
      .some((value) => value.toLowerCase().includes(q));
    const matchesCategory = !options.category || options.category === 'all' || game.category === options.category;
    return matchesQuery && matchesCategory;
  });
  return options.sort === 'title'
    ? [...matches].sort((a, b) => a.title.localeCompare(b.title))
    : matches;
}
