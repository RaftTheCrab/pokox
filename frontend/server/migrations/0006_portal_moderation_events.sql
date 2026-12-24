-- OD-1 D2 — Portal migration 0006 (append-only moderation review events).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0006.ts; a unit test asserts this file and
-- the embedded string match. Additive only: one new table, one index, and the
-- portal schema when missing. Append-only by design: no UPDATE/DELETE path is
-- ever granted or written; rows never carry moderator identity (CoC §2/§4).
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

CREATE TABLE IF NOT EXISTS portal.moderation_events (
  id                bigserial PRIMARY KEY,
  source            text NOT NULL,
  game_word         text NOT NULL,
  suspect_uids      text[] NOT NULL DEFAULT '{}',
  suspect_usernames text[] NOT NULL DEFAULT '{}',
  evidence_row_id   text,
  category          text NOT NULL,
  reason_code       text NOT NULL,
  created_at        timestamptz NOT NULL DEFAULT now()
);

-- Case triage reads are newest-first.
CREATE INDEX IF NOT EXISTS moderation_events_created_at_idx
  ON portal.moderation_events (created_at);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 6, 'portal_moderation_events'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 6);

COMMIT;
