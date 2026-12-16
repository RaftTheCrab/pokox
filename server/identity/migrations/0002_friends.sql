-- PokoX identity migration 0002: friends (the social half).
-- Canonical source of truth is the embedded kFriendsMigrationSql in
-- server/identity/include/poko/identity/postgres_account_store.hpp; a unit
-- test asserts this file and the embedded string match. States are owned by
-- P3 presence/chat semantics; this layer treats them as opaque.
CREATE TABLE IF NOT EXISTS pokox_friends (
  user_id    text NOT NULL REFERENCES pokox_accounts(user_id),
  friend_id  text NOT NULL REFERENCES pokox_accounts(user_id),
  state      text NOT NULL DEFAULT 'pending',
  created_at timestamptz NOT NULL DEFAULT now(),
  PRIMARY KEY (user_id, friend_id)
);
CREATE INDEX IF NOT EXISTS pokox_friends_friend_idx ON pokox_friends (friend_id);
