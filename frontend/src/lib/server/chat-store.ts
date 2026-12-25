// OD-8 D1 — Postgres-backed chat history for game lobbies. Messages are
// written server-side when the sender's browser observes the host's own CHAT
// relay echo (the host's confirmation that the message was accepted and
// fanned out), so nothing is stored that the host refused. Authorship is
// attributed here from the portal session — the browser never gets to pick
// the author of a stored row. All statements are parameterized; the DSN is
// never logged or echoed (see pg.ts).
import { ensureSchema, withFreshRead } from './pg';

/** Mirrors the host's relay cap: the host refuses >256 before fanning out. */
export const CHAT_MESSAGE_CAP = 256;

/** How many messages a returning user sees on join (newest-last). */
export const CHAT_HISTORY_LIMIT = 50;

/** Game words are launcher words: letters/digits/hyphens, bounded. */
const GAME_WORD_PATTERN = /^[a-z0-9-]{1,64}$/;

export class ChatMessageValidationError extends Error {}

export interface ChatHistoryRow {
  id: string;
  authorUid: string;
  authorUsername: string | null;
  body: string;
  createdAt: string;
}

function assertGameWord(gameWord: string): void {
  if (!GAME_WORD_PATTERN.test(gameWord)) {
    throw new ChatMessageValidationError('Invalid game word');
  }
}

/**
 * Persists one chat message for a game lobby. Throws
 * ChatMessageValidationError on an empty, over-cap, or wrongly-shaped
 * message; the caller maps that to HTTP 400.
 */
export async function writeChatMessage(
  gameWord: string,
  authorUid: string,
  authorUsername: string | null,
  body: string,
): Promise<void> {
  assertGameWord(gameWord);
  const uid = authorUid.trim();
  if (uid.length === 0 || uid.length > 64) {
    throw new ChatMessageValidationError('Invalid author uid');
  }
  const trimmed = body.trim();
  if (trimmed.length === 0) {
    throw new ChatMessageValidationError('Chat message is empty');
  }
  if (trimmed.length > CHAT_MESSAGE_CAP) {
    throw new ChatMessageValidationError('Chat message exceeds 256 characters');
  }
  await ensureSchema();
  // Origin write (no cache); a transaction keeps the write off Hyperdrive's
  // query snapshot entirely (see withFreshRead in pg.ts).
  await withFreshRead(async (client) => {
    await client.query(
      'INSERT INTO portal.pokox_chat_messages (game_word, author_uid, author_username, body) VALUES ($1, $2, $3, $4)',
      [gameWord, uid, authorUsername, trimmed],
    );
  });
}

/**
 * Loads a lobby's chat history newest-last, capped at `limit` (default 50).
 * Rows map 1:1 to ChatHistoryRow; the caller renders own-uid as You.
 */
export async function readChatHistory(
  gameWord: string,
  limit: number = CHAT_HISTORY_LIMIT,
): Promise<ChatHistoryRow[]> {
  assertGameWord(gameWord);
  const capped = Math.max(1, Math.min(CHAT_HISTORY_LIMIT, Math.floor(limit)));
  await ensureSchema();
  // Fresh read: a message sent seconds ago must appear in history immediately.
  const result = await withFreshRead((client) =>
    client.query(
      'SELECT id, author_uid, author_username, body, created_at FROM portal.pokox_chat_messages WHERE game_word = $1 ORDER BY created_at DESC, id DESC LIMIT $2',
      [gameWord, capped],
    ),
  );
  const rows = result.rows as Array<{
    id: string | number;
    author_uid: string;
    author_username: string | null;
    body: string;
    created_at: Date | string;
  }>;
  // Newest-first on the wire query, newest-last for rendering.
  return rows
    .map((row) => ({
      id: String(row.id),
      authorUid: row.author_uid,
      authorUsername: row.author_username,
      body: row.body,
      createdAt: new Date(row.created_at).toISOString(),
    }))
    .reverse();
}
