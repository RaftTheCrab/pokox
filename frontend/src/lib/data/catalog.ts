export type GameCategory = 'co-op' | 'sandbox';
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
  /** Rendered on the detail page only when a game actually defines links. */
  socialLinks?: { label: string; href: string }[];
}

/** Development catalog, not a live popularity or availability feed. */
export const CATALOG_GAMES: GameEntry[] = [
  {
    word: 'bakery',
    title: 'Poko Bakery',
    creator: 'PokoX',
    description: 'A little bakery. A lot to do. Team up with friends and make something good together.',
    genre: 'Co-op',
    category: 'co-op',
    tags: ['Co-op', 'Simulation', 'Baking'],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
  },
  {
    word: 'playground',
    title: 'Poko Playground',
    creator: 'PokoX',
    description: 'Stack it. Knock it down. See what happens. A physics sandbox for your next big little idea.',
    genre: 'Sandbox',
    category: 'sandbox',
    tags: ['Sandbox', 'Physics', 'Multiplayer'],
    playing: null,
    cap: 20,
    platforms: ['Windows', 'Android'],
    offlineSupported: true,
  },
];

export const CATALOG_CATEGORIES = [
  { value: 'all', label: 'All games' },
  { value: 'co-op', label: 'Co-op' },
  { value: 'sandbox', label: 'Sandbox' },
] as const;

export type CatalogCategory = (typeof CATALOG_CATEGORIES)[number]['value'];

export function normalizeCategory(value: string): CatalogCategory {
  return CATALOG_CATEGORIES.find((category) => category.value === value)?.value ?? 'all';
}

export function normalizeSort(value: string): CatalogSort {
  return value === 'title' ? 'title' : 'featured';
}

export function findGameByWord(word: string): GameEntry | undefined {
  return CATALOG_GAMES.find((game) => game.word.toLowerCase() === word.toLowerCase());
}

export function searchGames(
  query: string,
  options: { category?: CatalogCategory; sort?: CatalogSort } = {},
): GameEntry[] {
  const q = query.trim().toLowerCase();
  const games = CATALOG_GAMES.filter((game) => {
    const matchesQuery = !q || [game.title, game.word, game.genre, game.creator, game.description, ...game.tags]
      .some((value) => value.toLowerCase().includes(q));
    const matchesCategory = !options.category || options.category === 'all' || game.category === options.category;
    return matchesQuery && matchesCategory;
  });
  return options.sort === 'title' ? games.sort((a, b) => a.title.localeCompare(b.title)) : games;
}
