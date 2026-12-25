// OD-1 D1 — Per-player game feedback (like/dislike votes) behind the like-%
// badge. game_id is the game's live word (the portal's stable game identity —
// chat, favorites, and reports key on it too); account_id is the pokox_accounts
// user_id resolved from the session. A vote is one row per rater per game:
// voting the same value again toggles it off, the opposite value flips the row.
// All statements are parameterized.
import { ensureSchema, withFreshRead } from './pg';

export type FeedbackValue = 1 | -1;

export interface FeedbackState {
  /** The rater's vote after this request; null when it was toggled off. */
  voted: FeedbackValue | null;
  /** Likes ÷ total votes, 0–100 rounded; null when no votes exist. */
  likePct: number | null;
}

/**
 * Pure like-% aggregate: likes over total votes, rounded to the nearest whole
 * percent; null when nobody has voted (an absent badge, never a fabricated 0%).
 */
export function computeLikePct(likes: number, dislikes: number): number | null {
  const total = likes + dislikes;
  if (total <= 0) return null;
  return Math.round((likes / total) * 100);
}

function likePctFromRow(row: { likes: unknown; total: unknown }): number | null {
  return computeLikePct(Number(row.likes), Number(row.total) - Number(row.likes));
}

/**
 * Applies one vote: insert when unvoted, flip to the opposite value when the
 * stored value differs, and toggle OFF when the same value is voted again —
 * a double-vote flips state instead of erroring. Runs in one transaction so
 * the returned likePct always reflects this request's own write.
 */
export async function setGameFeedback(
  gameId: string,
  accountId: string,
  value: FeedbackValue,
): Promise<FeedbackState> {
  await ensureSchema();
  return withFreshRead(async (client) => {
    const existing = await client.query<{ value: number }>(
      'SELECT value FROM portal.game_feedback WHERE game_id = $1 AND account_id = $2',
      [gameId, accountId],
    );
    let voted: FeedbackValue | null = value;
    if (existing.rows.length === 0) {
      // ON CONFLICT guards the concurrent-first-vote race: the loser becomes
      // an update to the same value instead of a 23505 error.
      await client.query(
        `INSERT INTO portal.game_feedback (game_id, account_id, value)
         VALUES ($1, $2, $3)
         ON CONFLICT (game_id, account_id) DO UPDATE SET value = EXCLUDED.value`,
        [gameId, accountId, value],
      );
    } else if (Number(existing.rows[0].value) === value) {
      // Same vote again = un-vote (the flip-on-double-vote rule).
      await client.query(
        'DELETE FROM portal.game_feedback WHERE game_id = $1 AND account_id = $2',
        [gameId, accountId],
      );
      voted = null;
    } else {
      await client.query(
        'UPDATE portal.game_feedback SET value = $3 WHERE game_id = $1 AND account_id = $2',
        [gameId, accountId, value],
      );
    }

    const agg = await client.query<{ likes: unknown; total: unknown }>(
      `SELECT COUNT(*) FILTER (WHERE value = 1) AS likes, COUNT(*) AS total
         FROM portal.game_feedback
        WHERE game_id = $1`,
      [gameId],
    );
    return { voted, likePct: likePctFromRow(agg.rows[0]) };
  });
}

/**
 * Like-% for every listed game in one GROUP BY read, for the catalog overlay.
 * Games with no votes (or no rows at all) read as null — the badge hides, it
 * never fabricates a percentage. Throws on infrastructure failure; the caller
 * (catalog-server) degrades to badge-less cards.
 */
export async function readLikePcts(
  gameIds: readonly string[],
): Promise<Map<string, number | null>> {
  if (gameIds.length === 0) return new Map();
  await ensureSchema();
  const rows = await withFreshRead(async (client) =>
    client.query<{ game_id: string; likes: unknown; total: unknown }>(
      `SELECT game_id,
              COUNT(*) FILTER (WHERE value = 1) AS likes,
              COUNT(*) AS total
         FROM portal.game_feedback
        WHERE game_id = ANY($1)
        GROUP BY game_id`,
      // The array is ONE bind parameter (serialized to a Postgres array
      // literal for ANY($1)); spreading it would bind one param per word.
      [gameIds as unknown as string[]],
    ),
  );
  const pcts = new Map<string, number | null>();
  for (const gameId of gameIds) pcts.set(gameId, null);
  for (const row of rows.rows) {
    pcts.set(row.game_id, likePctFromRow(row));
  }
  return pcts;
}

/** OD-1 D6 — like-velocity window for the Up-and-Coming carousel, in days. */
export const UP_AND_COMING_WINDOW_DAYS = 7;

/**
 * Recent like velocity per game: the count of like votes cast inside the
 * window, for the Up-and-Coming carousel's ordering. Reads through the
 * created_at index (migration 0008). Games with no recent like are simply
 * absent from the result — absence means "not trending", never zero activity
 * inferred. Throws on infrastructure failure; the caller degrades honestly.
 */
export async function readRecentLikeCounts(
  gameIds: readonly string[],
  windowDays: number = UP_AND_COMING_WINDOW_DAYS,
): Promise<Map<string, number>> {
  if (gameIds.length === 0) return new Map();
  await ensureSchema();
  const rows = await withFreshRead(async (client) =>
    client.query<{ game_id: string; recent_likes: unknown }>(
      `SELECT game_id, COUNT(*) AS recent_likes
         FROM portal.game_feedback
        WHERE value = 1
          AND created_at >= now() - make_interval(days => $1::int)
          AND game_id = ANY($2)
        GROUP BY game_id`,
      [windowDays, gameIds as unknown as string[]],
    ),
  );
  const counts = new Map<string, number>();
  for (const row of rows.rows) counts.set(row.game_id, Number(row.recent_likes));
  return counts;
}
