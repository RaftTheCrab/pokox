-- MOD-01: moderator hash keys (spec 10). The server stores only the SHA-256
-- of the token (key_hash); the token itself is returned once at issuance.
-- A row is consumed by the first claim that names a report, so a reused key
-- finds consumed_at set and is rejected. Claims themselves go to audit_log as
-- action 'mod_claim' with the key hash in detail.
CREATE TABLE moderator_keys (
  key_hash      TEXT PRIMARY KEY CHECK (key_hash ~ '^[0-9a-f]{64}$'),
  moderator_id  TEXT NOT NULL CHECK (length(moderator_id) > 0),
  shift_id      TEXT NOT NULL CHECK (length(shift_id) > 0),
  device_hash   TEXT NOT NULL CHECK (length(device_hash) > 0),
  issued_at     TIMESTAMPTZ NOT NULL,
  expires_at    TIMESTAMPTZ NOT NULL,
  consumed_at   TIMESTAMPTZ,
  report_id     TEXT,
  CHECK (expires_at = issued_at + INTERVAL '24 hours'),
  CHECK ((consumed_at IS NULL) = (report_id IS NULL))
);

CREATE INDEX idx_moderator_keys_open
  ON moderator_keys (moderator_id, shift_id) WHERE consumed_at IS NULL;
