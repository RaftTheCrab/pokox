// Portal migration 0010: persistent BFF tables (direct messages, communities,
// support tickets, and player favorites). Canonical SQL lives here;
// server/migrations/0010_portal_bff_persistence.sql must match it exactly
// (asserted by tests/unit/migration-0010.test.ts). Every statement is
// idempotent so the portal and host migration runner can race safely.
export const K_PORTAL_MIGRATION_SQL = `-- Portal migration 0010 (persistent BFF tables).
-- Canonical source of truth is the embedded K_PORTAL_MIGRATION_SQL in
-- frontend/src/lib/server/migration-0010.ts; a unit test asserts this file and
-- the embedded string match. Additive only: new tables and indexes in the
-- portal schema.
BEGIN;

CREATE SCHEMA IF NOT EXISTS portal;

CREATE TABLE IF NOT EXISTS portal.direct_messages (
  id            text PRIMARY KEY,
  thread_key    text NOT NULL,
  from_username text NOT NULL,
  to_username   text NOT NULL,
  body          text NOT NULL,
  read          boolean NOT NULL DEFAULT false,
  created_at    timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS direct_messages_thread_created_idx
  ON portal.direct_messages (thread_key, created_at);

CREATE INDEX IF NOT EXISTS direct_messages_recipient_unread_idx
  ON portal.direct_messages (lower(to_username), read);

CREATE TABLE IF NOT EXISTS portal.communities (
  id               text PRIMARY KEY,
  name             text NOT NULL,
  description      text NOT NULL DEFAULT '',
  creator_username text NOT NULL,
  created_at       timestamptz NOT NULL DEFAULT now()
);

CREATE TABLE IF NOT EXISTS portal.community_members (
  community_id text NOT NULL,
  username     text NOT NULL,
  joined_at    timestamptz NOT NULL DEFAULT now(),
  PRIMARY KEY (community_id, username)
);

CREATE TABLE IF NOT EXISTS portal.support_tickets (
  id         text PRIMARY KEY,
  username   text NOT NULL,
  subject    text NOT NULL,
  category   text NOT NULL,
  message    text NOT NULL,
  status     text NOT NULL DEFAULT 'open',
  created_at timestamptz NOT NULL DEFAULT now()
);

CREATE INDEX IF NOT EXISTS support_tickets_username_created_idx
  ON portal.support_tickets (lower(username), created_at);

CREATE TABLE IF NOT EXISTS portal.player_favorites (
  username   text NOT NULL,
  game_word  text NOT NULL,
  created_at timestamptz NOT NULL DEFAULT now(),
  PRIMARY KEY (username, game_word)
);

INSERT INTO pokox_schema_migrations (version, name)
SELECT 7, 'portal_bff_persistence'
WHERE NOT EXISTS (SELECT 1 FROM pokox_schema_migrations WHERE version = 7);

COMMIT;
`;
