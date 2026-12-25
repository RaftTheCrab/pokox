-- MOD-02: the audit log is append-only (spec 10: permanent, exported daily).
-- Any UPDATE, DELETE or TRUNCATE raises instead of touching a row; INSERT stays
-- open to the moderation Workers. The export manifest lives in its own
-- append-only table so a day cannot be exported twice under different content.
CREATE OR REPLACE FUNCTION audit_log_reject_mutation() RETURNS trigger
LANGUAGE plpgsql AS $$
BEGIN
  RAISE EXCEPTION 'audit_log is append-only: % rejected', TG_OP
    USING ERRCODE = 'check_violation';
  RETURN NULL;
END $$;

CREATE TRIGGER audit_log_no_update_delete
  BEFORE UPDATE OR DELETE ON audit_log
  FOR EACH ROW EXECUTE FUNCTION audit_log_reject_mutation();

CREATE TRIGGER audit_log_no_truncate
  BEFORE TRUNCATE ON audit_log
  FOR EACH STATEMENT EXECUTE FUNCTION audit_log_reject_mutation();

CREATE TABLE audit_exports (
  id          BIGINT GENERATED ALWAYS AS IDENTITY PRIMARY KEY,
  covers_from BIGINT NOT NULL CHECK (covers_from > 0),
  covers_to   BIGINT NOT NULL CHECK (covers_to >= covers_from),
  row_count   BIGINT NOT NULL CHECK (row_count >= 0),
  sha256      TEXT NOT NULL CHECK (sha256 ~ '^[0-9a-f]{64}$'),
  exported_at TIMESTAMPTZ NOT NULL DEFAULT now(),
  UNIQUE (covers_to)
);

CREATE TRIGGER audit_exports_no_update_delete
  BEFORE UPDATE OR DELETE ON audit_exports
  FOR EACH ROW EXECUTE FUNCTION audit_log_reject_mutation();

CREATE TRIGGER audit_exports_no_truncate
  BEFORE TRUNCATE ON audit_exports
  FOR EACH STATEMENT EXECUTE FUNCTION audit_log_reject_mutation();
