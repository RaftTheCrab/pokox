-- OD-8 D1 — Portal migration 0004 (persistent chat history on the shared identity store).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0004.ts; a unit test asserts this file and
-- the embedded string match. Additive only: creates one new table and one
-- index; alters nothing host-owned.
BEGIN;

CREATE TABLE IF NOT EXISTS pokox_chat_messages (
  id              bigserial PRIMARY KEY,
  game_word       text NOT NULL,
  author_uid      text NOT NULL,
  author_username text,
  body            text NOT NULL,
  created_at      timestamptz NOT NULL DEFAULT now()
);

-- History loads are always per-game-word, newest-first.
CREATE INDEX IF NOT EXISTS pokox_chat_messages_game_word_created_at_idx
  ON pokox_chat_messages (game_word, created_at);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 4, 'portal_chat_history'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 4);

COMMIT;
