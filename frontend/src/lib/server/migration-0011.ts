// Portal migration 0011: DB-backed developer API keys for Poko Studio.
// Plaintext secrets are NEVER stored — only their SHA-256 hex digest.
// Canonical SQL lives here; server/migrations/0011_portal_studio_keys.sql must
// match it exactly (asserted by tests/unit/migration-0011.test.ts).
export const K_PORTAL_MIGRATION_SQL = `-- Portal migration 0011 (DB-backed Studio API keys).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0011.ts; a unit test asserts this file and
-- the embedded string match. Additive only: one table and one index in the
-- portal schema.
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

CREATE TABLE IF NOT EXISTS portal.studio_api_keys (
  id          text PRIMARY KEY,
  owner_uid   text NOT NULL,
  label       text NOT NULL,
  prefix      text NOT NULL,
  secret_hash text NOT NULL,
  scopes      text[] NOT NULL DEFAULT '{}',
  created_at  timestamptz NOT NULL DEFAULT now(),
  revoked_at  timestamptz
);

CREATE INDEX IF NOT EXISTS studio_api_keys_owner_idx
  ON portal.studio_api_keys (lower(owner_uid), created_at);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 8, 'portal_studio_keys'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 8);

COMMIT;
`;
