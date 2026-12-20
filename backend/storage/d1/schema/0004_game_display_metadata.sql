-- P4 D1: display metadata on the registry's games table.
-- The portal catalog renders from GET /v1/catalog, so the metadata the
-- GameEntry UI shows (title, description, artwork, category, tags,
-- platforms) lives where the registry lives: one source of truth, written
-- through the service-token /v1/publish route. Columns are nullable and
-- added via ALTER TABLE so every existing game row survives unchanged.
ALTER TABLE games ADD COLUMN title TEXT;
ALTER TABLE games ADD COLUMN description TEXT;
ALTER TABLE games ADD COLUMN artwork_cid TEXT;
ALTER TABLE games ADD COLUMN category TEXT;
-- Tags and platforms are stored as JSON arrays of strings.
ALTER TABLE games ADD COLUMN tags TEXT;
ALTER TABLE games ADD COLUMN platforms TEXT;
