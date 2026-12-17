// OD-6 D1 — Portal migration 0003: per-player state, additive to the host's
// identity schema (0001 accounts, 0002 friends). Canonical SQL lives here;
// server/migrations/0003_portal_player_state.sql must match it exactly
// (asserted by tests/unit/migration-0003.test.ts). Every statement is
// idempotent so the portal and the host's migration runner can race safely;
// the ledger row uses INSERT ... WHERE NOT EXISTS so the host's ledger table
// needs no unique constraint on version.
export const K_PORTAL_MIGRATION_SQL = `-- OD-6 D1 — Portal migration 0003 (player state on the shared identity store).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0003.ts; a unit test asserts this file and
-- the embedded string match. Additive only: the host owns the original
-- columns of pokox_accounts and pokox_friends and is never altered.
BEGIN;

CREATE TABLE IF NOT EXISTS pokox_player_state (
  account_id  text PRIMARY KEY REFERENCES pokox_accounts(user_id),
  wallet      jsonb NOT NULL DEFAULT '{"balance": 250, "transactions": [{"id": "starter-grant", "label": "Starter Pokoins Grant", "delta": 250, "at": "2026-12-13T00:00:00.000Z"}]}'::jsonb,
  avatar      jsonb NOT NULL DEFAULT '{}'::jsonb,
  inventory   jsonb NOT NULL DEFAULT '{"ownedIds": [], "equippedIds": []}'::jsonb,
  updated_at  timestamptz NOT NULL DEFAULT now()
);

-- Portal-resolvable handle on the canonical account row. Nullable: host-side
-- SIGNIN rows keep it NULL until identity unification assigns one.
ALTER TABLE pokox_accounts ADD COLUMN IF NOT EXISTS username text;

-- Case-insensitive uniqueness for the portal handle. NULLs (host rows) never
-- conflict; Postgres b-tree unique indexes treat NULL as distinct.
CREATE UNIQUE INDEX IF NOT EXISTS pokox_accounts_username_key
  ON pokox_accounts (lower(username));

-- Marks which surface wrote an edge. The host's queries are column-explicit
-- and treat state as opaque, so the extra column is invisible to them.
ALTER TABLE pokox_friends ADD COLUMN IF NOT EXISTS source text NOT NULL DEFAULT 'host';

INSERT INTO pokox_schema_migrations (version, name)
SELECT 3, 'portal_player_state'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 3);

COMMIT;
`;
