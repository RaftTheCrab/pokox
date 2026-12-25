-- D1 registry migration: takedowns (PUB-10).
-- Apply after 0002 using the D1 migration runner. A takedown is terminal in
-- v1: the game row keeps status 'taken_down', releases and audit rows stay
-- untouched, and this table records the reason code shown to players, the
-- audit detail and actor, the word that was live, and the refund rule the
-- exchange applies (spec 09: last price minus 15%, treasury -> player). The
-- ledger is never written here.
CREATE TABLE takedowns (
  game_id            TEXT    PRIMARY KEY,
  reason             TEXT    NOT NULL CHECK (reason IN (
                               'dmca', 'legal_order', 'tos_violation',
                               'malware', 'owner_request')),
  detail             TEXT    NOT NULL CHECK (length(detail) > 0),
  actor_id           TEXT    NOT NULL CHECK (length(actor_id) > 0),
  taken_down_at      INTEGER NOT NULL,
  live_word          TEXT    NOT NULL,
  refund_basis_points INTEGER NOT NULL CHECK (refund_basis_points > 0
                               AND refund_basis_points < 10000)
);

-- Reinstatement is the moderation appeal flow (MOD-08); a reinstated game
-- keeps its takedown row for the audit trail and flips its status back.
