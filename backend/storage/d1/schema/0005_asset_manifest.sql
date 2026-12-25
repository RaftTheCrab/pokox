-- D3 (OD-4 P5): the asset manifest joins the release row.
-- A release may carry a JSON object mapping mesh asset keys to chunk-store
-- CIDs (64 lowercase hex) so the client can fetch and hash-verify the scene's
-- referenced PMES bytes. Nullable: releases published without a manifest keep
-- NULL and every existing consumer sees the old shape. Forward-only.
ALTER TABLE releases ADD COLUMN asset_manifest TEXT;
