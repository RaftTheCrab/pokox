// OD-7 P1 — Portal migration 0005: dedicated portal schema. Canonical SQL
// lives here; server/migrations/0005_portal_schema.sql must match it exactly
// (asserted by tests/unit/migration-0005.test.ts). Creates the portal schema
// and moves the two portal-exclusive tables (pokox_player_state,
// pokox_chat_messages) into it; the host-owned tables stay in public until the
// host redeploy (OD-7 sequencing). SET SCHEMA cannot carry IF NOT EXISTS, so
// idempotence comes from a to_regclass guard per table inside a DO block — the
// documented test-pattern extension for this migration (see the test header).
//
// Manual rollback (via psql):
//   ALTER TABLE portal.pokox_player_state SET SCHEMA public;
//   ALTER TABLE portal.pokox_chat_messages SET SCHEMA public;
export const K_PORTAL_MIGRATION_SQL = `-- OD-7 P1 — Portal migration 0005 (dedicated portal schema).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0005.ts; a unit test asserts this file and
-- the embedded string match. Creates the portal schema and moves the two
-- portal-exclusive tables into it; host-owned tables stay in public until the
-- host redeploy. SET SCHEMA cannot carry IF NOT EXISTS, so each move is
-- guarded by to_regclass inside a DO block (documented test-pattern extension).
-- Manual rollback (via psql):
--   ALTER TABLE portal.pokox_player_state SET SCHEMA public;
--   ALTER TABLE portal.pokox_chat_messages SET SCHEMA public;
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

DO $$
BEGIN
IF to_regclass('public.pokox_player_state') IS NOT NULL THEN
ALTER TABLE public.pokox_player_state SET SCHEMA portal;
END IF;
IF to_regclass('public.pokox_chat_messages') IS NOT NULL THEN
ALTER TABLE public.pokox_chat_messages SET SCHEMA portal;
END IF;
END $$;

INSERT INTO pokox_schema_migrations (version, name)
SELECT 5, 'portal_schema' WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 5);

COMMIT;
`;
