// OD-1 D1 — Portal migration 0007: per-player game feedback (like/dislike
// votes) powering the like-% badge. Canonical SQL lives here;
// server/migrations/0007_game_feedback.sql must match it exactly (asserted by
// tests/unit/migration-0007.test.ts). Every statement is idempotent so the
// portal and the host's migration runner can race safely. The table lives in
// the portal schema; nothing host-owned is touched.
export const K_PORTAL_MIGRATION_SQL = `-- OD-1 D1 — Portal migration 0007 (per-player game feedback: like/dislike votes).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0007.ts; a unit test asserts this file and
-- the embedded string match. Additive only: one new table, one index, and the
-- portal schema when missing — host-owned tables are never altered.
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

-- game_id carries the game's live_word: the portal's stable game identity —
-- chat, favorites, and reports all key on it, and a vote request arrives with
-- the word (POST /api/games/[word]/feedback). One row per rater per game;
-- re-voting is an UPDATE or DELETE, never a second row.
CREATE TABLE IF NOT EXISTS portal.game_feedback (
  game_id    text NOT NULL,
  account_id text NOT NULL,
  value      smallint NOT NULL CHECK (value IN (1, -1)),
  created_at timestamptz NOT NULL DEFAULT now(),
  CONSTRAINT game_feedback_game_account_key UNIQUE (game_id, account_id)
);

-- The like-% badge aggregates every card grid by game.
CREATE INDEX IF NOT EXISTS game_feedback_game_idx
  ON portal.game_feedback (game_id);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 7, 'game_feedback'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 7);

COMMIT;
`;
