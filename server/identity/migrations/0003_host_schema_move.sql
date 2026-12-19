-- OD-7 P2 — Host migration host_schema_move (host tables follow the portal's
-- tables into the portal schema). Canonical source of truth is the embedded
-- kHostSchemaMoveCreateSchemaSql + kHostSchemaMoveDoSql pair in
-- include/poko/identity/postgres_account_store.hpp; a unit test asserts this
-- file and the embedded strings match. It records in the shared ledger under
-- version 1000003 (host-reserved): the ledger's small ints belong to the
-- portal's migration history, and the original version-3 record collided
-- with the backfilled history (OD-7 fix-forward). SET SCHEMA cannot carry IF
-- NOT EXISTS, so each move is to_regclass-guarded inside a DO block (the
-- same idiom as the portal's 0005). The ledger branch backfills an empty
-- search_path-created portal ledger and drops the public shell — the one
-- guarded destructive statement here, intentional. Manual rollback (via psql):
--   ALTER TABLE portal.pokox_accounts SET SCHEMA public;
--   ALTER TABLE portal.pokox_friends SET SCHEMA public;
--   ALTER TABLE portal.pokox_schema_migrations SET SCHEMA public;
CREATE SCHEMA IF NOT EXISTS portal;

DO $$
BEGIN
IF to_regclass('public.pokox_accounts') IS NOT NULL THEN
ALTER TABLE public.pokox_accounts SET SCHEMA portal;
END IF;
IF to_regclass('public.pokox_friends') IS NOT NULL THEN
ALTER TABLE public.pokox_friends SET SCHEMA portal;
END IF;
IF to_regclass('public.pokox_schema_migrations') IS NOT NULL THEN
IF to_regclass('portal.pokox_schema_migrations') IS NULL THEN
ALTER TABLE public.pokox_schema_migrations SET SCHEMA portal;
ELSE
INSERT INTO portal.pokox_schema_migrations (version, name, applied_at)
SELECT version, name, applied_at FROM public.pokox_schema_migrations s
WHERE NOT EXISTS (SELECT 1 FROM portal.pokox_schema_migrations p WHERE p.version = s.version);
DROP TABLE public.pokox_schema_migrations;
END IF;
END IF;
END $$;
