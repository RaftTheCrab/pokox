-- BAK-01: part 4 — the P5 economy seam (spec D1/D2, blueprint art_dx2JP7Ll).
-- Adds what the portal-side ledger adapter needs beyond 0002: the cosmetic
-- catalogue (seeded from the portal's STORE_ITEMS by the adapter, so purchases
-- validate item id + price server-side, never against the client) and the
-- share listing rows for the Exchange (spec D2 wires the routes; escrow value
-- itself lives in the ledger under the `escrow:<listing id>` account — this
-- table holds only listing state, so a listing freeze is a reversible row
-- update while every Pokoin movement stays a balanced ledger transaction).
--
-- Ownership of cosmetics is never stored here: it is derived from
-- ledger_entries asset_buy rows (meta->>'item_id'), per the D1 cutover.
--
-- Convention note: backend migrations are applied once each by migrate.sh
-- (schema_migrations gate), so statements are plain DDL like 0002/0003.

CREATE TABLE cosmetic_catalogue (
  item_id       TEXT PRIMARY KEY,
  name          TEXT NOT NULL,
  category      TEXT NOT NULL,
  creator       TEXT NOT NULL,                -- developer account id: developer:<creator>
  price_pokoins BIGINT NOT NULL CHECK (price_pokoins >= 0),
  kind          TEXT NOT NULL DEFAULT 'cosmetic'
                CHECK (kind IN ('cosmetic', 'model', 'audio', 'gameplay')),
  power_bonus   BIGINT NOT NULL DEFAULT 0,    -- any nonzero value is gameplay power (GAME-08)
  updated_at    TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE TABLE share_listings (
  id            BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
  game_id       BIGINT NOT NULL REFERENCES games(id),
  seller_account TEXT NOT NULL,               -- ledger account, e.g. 'player:u-...'
  shares        BIGINT NOT NULL CHECK (shares > 0),
  price         BIGINT NOT NULL CHECK (price > 0),
  status        TEXT NOT NULL DEFAULT 'open'
                CHECK (status IN ('open', 'filled', 'cancelled', 'frozen')),
  created_at    TIMESTAMPTZ NOT NULL DEFAULT now(),
  updated_at    TIMESTAMPTZ NOT NULL DEFAULT now()
);

CREATE INDEX idx_share_listings_game ON share_listings (game_id, status);
CREATE INDEX idx_share_listings_seller ON share_listings (seller_account, status);
