-- PokoX identity migration 0001: accounts.
-- Canonical source of truth is the embedded kAccountsMigrationSql in
-- server/identity/include/poko/identity/postgres_account_store.hpp; a unit
-- test asserts this file and the embedded string match. The migration runner
-- (same header) applies this file idempotently; it is also runnable by hand.
CREATE TABLE IF NOT EXISTS pokox_accounts (
  user_id      text PRIMARY KEY,
  firebase_uid text NOT NULL UNIQUE,
  email        text NOT NULL DEFAULT '',
  display_name text NOT NULL DEFAULT '',
  trust_level  smallint NOT NULL DEFAULT 1,
  roles        text[] NOT NULL DEFAULT '{}',
  device_ids   text[] NOT NULL DEFAULT '{}',
  created_at   timestamptz NOT NULL DEFAULT now(),
  updated_at   timestamptz NOT NULL DEFAULT now()
);
