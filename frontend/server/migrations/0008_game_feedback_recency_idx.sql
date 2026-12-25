-- OD-1 D6 — Portal migration 0008 (game_feedback recency index for Up-and-Coming ordering).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0008.ts; a unit test asserts this file and
-- the embedded string match. Additive only: one index — host-owned tables are
-- never altered.
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

-- The Up-and-Coming carousel ranks games by recent like velocity: a windowed
-- read over portal.game_feedback filtered on created_at. This index keeps
-- that window scan indexed at portal scale.
CREATE INDEX IF NOT EXISTS game_feedback_created_at_idx
  ON portal.game_feedback (created_at);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 8, 'game_feedback_recency_idx'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 8);

COMMIT;
