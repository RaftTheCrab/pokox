import type { GameEntry } from '@/lib/data/catalog';

export interface CarouselRow {
  title: string;
  games: readonly GameEntry[];
}

/**
 * OD-1 D2: builds the home-page carousel rows from real inputs only.
 * "Recommended For You" mirrors the passed games as-is (no invented
 * popularity data); "Continue" filters the recent-visit words down to
 * games that actually exist in the catalog, and is omitted when empty.
 */
export function buildCarouselRows(games: readonly GameEntry[], recentWords: string[] = []): CarouselRow[] {
  const rows: CarouselRow[] = [{ title: 'Recommended For You', games }];

  const seen = new Set<string>();
  const recent = recentWords
    .map((word) => games.find((game) => game.word === word))
    .filter((game): game is GameEntry => {
      if (!game) return false;
      if (seen.has(game.word)) return false;
      seen.add(game.word);
      return true;
    });

  if (recent.length > 0) {
    rows.push({ title: 'Continue', games: recent });
  }

  return rows;
}

export function readRecentWords(): string[] {
  try {
    const raw = window.localStorage.getItem('pokox_recent_games');
    const parsed: unknown = raw ? JSON.parse(raw) : [];
    return Array.isArray(parsed) ? parsed.filter((w): w is string => typeof w === 'string') : [];
  } catch {
    return [];
  }
}
