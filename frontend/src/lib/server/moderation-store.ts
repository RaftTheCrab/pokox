// OD-1 D2 — Append-only moderation review events (spec D3). The portal only
// emits detector-style raw material for Poko Mod's future /mod/* case
// creation; it never runs vote logic and never records moderator identity
// (Moderator CoC §2/§4). Categories follow moderation_gate.py's vocabulary
// convention: a lowercase category string, with reason_code = MOD_<CATEGORY>
// (gate line 78). All statements are parameterized; append-only means only
// INSERT is ever issued — no UPDATE/DELETE path exists.
import { ensureSchema, withFreshRead } from './pg';

export interface ModerationEventInput {
  /** Detector source, e.g. 'portal_chat_flood'. */
  source: string;
  gameWord: string;
  /** Firebase uids of the suspects, when verified. */
  suspectUids: readonly string[];
  /** Portal usernames of the suspects (session-verified where possible). */
  suspectUsernames: readonly string[];
  /** The stored chat row the event cites, when one exists. A flood event
   * carries null — the message was refused before storage by design. */
  evidenceRowId: string | null;
  /** Lowercase category from the moderation_gate.py vocabulary convention. */
  category: string;
}

/** Mirrors moderation_gate.py: reason_code = MOD_<CATEGORY uppercased>. */
export function reasonCodeFor(category: string): string {
  return `MOD_${category.toUpperCase()}`;
}

/**
 * Persists one append-only moderation event. Throws on infrastructure
 * failure; the chat route treats a failed audit sink as non-fatal (the abuse
 * block still returns 429) and surfaces the error to logs.
 */
export async function recordModerationEvent(event: ModerationEventInput): Promise<void> {
  await ensureSchema();
  await withFreshRead(async (client) => {
    await client.query(
      'INSERT INTO portal.moderation_events (source, game_word, suspect_uids, suspect_usernames, evidence_row_id, category, reason_code) VALUES ($1, $2, $3, $4, $5, $6, $7)',
      [
        event.source,
        event.gameWord,
        [...event.suspectUids],
        [...event.suspectUsernames],
        event.evidenceRowId,
        event.category,
        reasonCodeFor(event.category),
      ],
    );
  });
}
