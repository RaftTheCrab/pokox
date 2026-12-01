-- D1 registry migration: games and their word-versioned releases.
-- Apply after 0001 using the D1 migration runner; the tables are the
-- docs/plan/08 registry schema without word_reservations, which 0001 owns.
CREATE TABLE games (
  game_id TEXT PRIMARY KEY,
  developer_id TEXT NOT NULL,
  salt BLOB NOT NULL,
  live_word TEXT,
  live_position INTEGER NOT NULL DEFAULT 0,
  -- Bumped on every pointer move; the cache invalidation generation.
  live_generation INTEGER NOT NULL DEFAULT 0,
  status TEXT NOT NULL,
  created_at INTEGER NOT NULL
);

-- Append-only: a published release keeps its row forever. `position` orders
-- releases and is assigned as max(position) + 1 per game inside the publish
-- transaction; the three UNIQUE constraints are the registry's uniqueness
-- guarantees, not identifiers a publisher may reuse.
CREATE TABLE releases (
  release_id INTEGER PRIMARY KEY AUTOINCREMENT,
  game_id TEXT NOT NULL,
  word TEXT NOT NULL,
  word_key BLOB NOT NULL,
  position INTEGER NOT NULL,
  manifest_cid TEXT NOT NULL,
  asset_url TEXT,
  pkb_hash TEXT NOT NULL,
  previous_word TEXT,
  developer_sig BLOB NOT NULL,
  registry_sig BLOB NOT NULL,
  status TEXT NOT NULL,
  published_at INTEGER NOT NULL,
  min_client_pos INTEGER NOT NULL DEFAULT 0,
  UNIQUE (game_id, word),
  UNIQUE (game_id, word_key),
  UNIQUE (game_id, position)
);

-- Latest is the row with the highest position in Published status. Rollback
-- moves games.live_word to an earlier word without deleting any row.
CREATE INDEX idx_live ON releases (game_id, position DESC)
  WHERE status = 'published';

CREATE TABLE migrations (
  game_id TEXT NOT NULL,
  from_word TEXT NOT NULL,
  to_word TEXT NOT NULL,
  transform_cid TEXT NOT NULL,
  added_fields TEXT,
  removed_fields TEXT,
  validated INTEGER NOT NULL DEFAULT 0,
  -- The reverse transform; NULL when the release declared none, which blocks
  -- rollback across it until one exists.
  reverse_transform_cid TEXT,
  reverse_validated INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (game_id, from_word, to_word)
);

-- Append-only rollback audit: no UPDATE or DELETE path. sequence orders events.
CREATE TABLE release_audit (
  sequence INTEGER PRIMARY KEY AUTOINCREMENT,
  game_id TEXT NOT NULL,
  action TEXT NOT NULL,
  from_word TEXT NOT NULL,
  to_word TEXT NOT NULL,
  actor_id TEXT NOT NULL,
  reason TEXT NOT NULL,
  at INTEGER NOT NULL
);

CREATE TABLE client_builds (
  word TEXT PRIMARY KEY,
  position INTEGER NOT NULL,
  word_key BLOB NOT NULL,
  exe_url TEXT,
  apk_url TEXT,
  manifest_cid TEXT NOT NULL,
  signature BLOB NOT NULL,
  min_client_pos INTEGER NOT NULL,
  status TEXT NOT NULL
);
