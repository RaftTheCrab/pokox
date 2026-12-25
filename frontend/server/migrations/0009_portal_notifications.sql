-- OD-1 D3 — Portal migration 0009 (player notifications).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0009.ts; a unit test asserts this file and
-- the embedded string match. Additive only: one new table, one index, and the
-- portal schema when missing. account_id mirrors pokox_accounts.user_id by
-- value (no FK): the host table is never altered, and a host-side account
-- deletion must not be blocked by portal notification rows.
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

CREATE TABLE IF NOT EXISTS portal.notifications (
  id         bigserial PRIMARY KEY,
  account_id text NOT NULL,
  type       text NOT NULL,
  payload    jsonb NOT NULL DEFAULT '{}'::jsonb,
  read_at    timestamptz,
  created_at timestamptz NOT NULL DEFAULT now()
);

-- Bell reads are newest-first per account; the badge counts unread on the
-- same prefix scan.
CREATE INDEX IF NOT EXISTS notifications_account_created_idx
  ON portal.notifications (account_id, created_at DESC);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 7, 'portal_notifications'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 7);

COMMIT;
