-- P6 D3 (P5 gap 1): the release audit is append-only, enforced — not
-- documented. Mirrors the Postgres pattern (backend/storage/postgres/
-- migrations/0005_audit_immutable.sql): any direct UPDATE or DELETE raises
-- instead of touching a row, so the takedown/publish append path is the only
-- writer and a stray code path or direct-DB session cannot rewrite history.
CREATE TRIGGER release_audit_no_update
  BEFORE UPDATE ON release_audit
BEGIN
  SELECT RAISE(ABORT, 'release_audit is append-only: UPDATE rejected');
END;

CREATE TRIGGER release_audit_no_delete
  BEFORE DELETE ON release_audit
BEGIN
  SELECT RAISE(ABORT, 'release_audit is append-only: DELETE rejected');
END;
