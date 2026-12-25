// Portal migration 0012: server-side revoked session IDs (jti).
export const K_PORTAL_MIGRATION_SQL = `-- Portal migration 0012 (server-side session revocations).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0012.ts; additive only.
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

CREATE TABLE IF NOT EXISTS portal.revoked_sessions (
  jti        text PRIMARY KEY,
  expires_at timestamptz NOT NULL,
  revoked_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS revoked_sessions_expires_idx
  ON portal.revoked_sessions (expires_at);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 9, 'portal_session_revocations'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 9);

COMMIT;
`;
