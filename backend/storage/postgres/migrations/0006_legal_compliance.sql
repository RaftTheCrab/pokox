-- LEG-01..05: Server-side legal, age-gate, consent, PII-scrub, and takedown tracking.
-- Apply after 0005_audit_immutable.sql.
-- Enforces v1 rule: online accounts under 13 are disabled; telemetry/presence/chat
-- default to opt-in false; deletion scrubs PII after 30 days while retaining
-- ledger rows under a one-way pseudonym_hash.

CREATE TABLE user_legal_state (
  user_id                         BIGINT PRIMARY KEY REFERENCES users(id),
  age_tier                        TEXT NOT NULL
                                  CHECK (age_tier IN ('teen_13_17', 'adult_18_plus')),
  tos_version                     TEXT NOT NULL,
  tos_accepted_at                 TIMESTAMPTZ NOT NULL,
  privacy_version                 TEXT NOT NULL,
  privacy_accepted_at             TIMESTAMPTZ NOT NULL,
  developer_agreement_version     TEXT,
  developer_agreement_accepted_at TIMESTAMPTZ,
  telemetry_opt_in                BOOLEAN NOT NULL DEFAULT FALSE,
  presence_opt_in                 BOOLEAN NOT NULL DEFAULT FALSE,
  chat_opt_in                     BOOLEAN NOT NULL DEFAULT FALSE,
  deletion_requested_at           TIMESTAMPTZ,
  pii_scrubbed_at                 TIMESTAMPTZ,
  pseudonym_hash                  TEXT UNIQUE,
  CHECK (
    age_tier <> 'teen_13_17' OR telemetry_opt_in = FALSE
  )
);

CREATE TABLE takedown_notices (
  id                              BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
  game_id                         BIGINT NOT NULL REFERENCES games(id),
  notice_type                     TEXT NOT NULL
                                  CHECK (notice_type IN (
                                    'dmca', 'ph_ra8293', 'eu_dsa', 'court_order', 'rule_copy'
                                  )),
  status                          TEXT NOT NULL DEFAULT 'received'
                                  CHECK (status IN (
                                    'received', 'enforced', 'counter_noticed', 'restored', 'rejected'
                                  )),
  reason_code                     TEXT NOT NULL,
  developer_indemnity_ack         BOOLEAN NOT NULL DEFAULT TRUE,
  received_at                     TIMESTAMPTZ NOT NULL DEFAULT now(),
  enforced_at                     TIMESTAMPTZ,
  counter_notice_at               TIMESTAMPTZ
);

CREATE INDEX idx_user_legal_deletion_due
  ON user_legal_state (deletion_requested_at)
  WHERE deletion_requested_at IS NOT NULL AND pii_scrubbed_at IS NULL;

CREATE INDEX idx_takedown_notices_game
  ON takedown_notices (game_id, status);
