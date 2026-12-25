import type { GameEntry } from '@/lib/data/catalog';

export interface CarouselRow {
  title: string;
  games: readonly GameEntry[];
}

/**
 * OD-1 D2: builds the home-page "Continue" carousel row from real inputs only.
 * "Recommended For You" is rendered server-side on the home page, so this
 * builder must NOT repeat it — it only derives the Continue row (filtered to
 * games that actually exist in the catalog, omitted when empty). Duplicate
 * headings were a live defect before this was tightened.
 */
export function buildCarouselRows(games: readonly GameEntry[], recentWords: string[] = []): CarouselRow[] {
  const seen = new Set<string>();
  const recent = recentWords
    .map((word) => games.find((game) => game.word === word))
    .filter((game): game is GameEntry => {
      if (!game) return false;
      if (seen.has(game.word)) return false;
      seen.add(game.word);
      return true;
    });

  if (recent.length === 0) return [];

  return [{ title: 'Continue', games: recent }];
}

/** OD-1 D6 — the second home carousel's heading, distinct from Recommended For You. */
export const UP_AND_COMING_TITLE = 'Up-and-Coming';

/**
 * OD-1 D6 — builds the "Up-and-Coming" row: the catalog games with recent
 * like velocity, ranked by that velocity (ties keep catalog order). Returns
 * null when no game has recent likes — the carousel renders nothing rather
 * than a fabricated ranking. Ordering is deliberately different from the
 * "Recommended For You" grid, which keeps catalog (featured) order.
 */
export function buildUpAndComingRow(
  games: readonly GameEntry[],
  recentLikeCounts: ReadonlyMap<string, number>,
): CarouselRow | null {
  const scored = games
    .map((game, index) => ({ game, index, likes: recentLikeCounts.get(game.word) ?? 0 }))
    .filter((entry) => entry.likes > 0);
  if (scored.length === 0) return null;
  scored.sort((a, b) => b.likes - a.likes || a.index - b.index);
  return { title: UP_AND_COMING_TITLE, games: scored.map((entry) => entry.game) };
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
