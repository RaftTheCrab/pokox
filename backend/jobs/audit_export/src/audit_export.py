from __future__ import annotations

import hashlib
import json
import sqlite3
from dataclasses import asdict, dataclass

# P6 D3 (P5 gap 2): the daily audit export the Postgres 0005 audit_exports
# manifest anticipates (row count + SHA-256, one export per day). Reads the
# control plane's append-only `release_audit` table (d1 0006's triggers make
# it immutable) and emits one JSON artifact: a manifest over the covered
# sequence range plus the rows themselves, so a cold archive can prove the
# audit trail it holds is exactly what the registry recorded.


@dataclass(frozen=True)
class AuditExportManifest:
    covers_from: int
    covers_to: int
    row_count: int
    sha256: str


def export_rows(rows: list[dict]) -> AuditExportManifest:
    """Pure core: one canonical manifest over audit rows in sequence order."""
    if not rows:
        raise ValueError("empty audit export: nothing to certify")
    canonical = json.dumps(rows, sort_keys=True, separators=(",", ":")).encode()
    return AuditExportManifest(
        covers_from=int(rows[0]["sequence"]),
        covers_to=int(rows[-1]["sequence"]),
        row_count=len(rows),
        sha256=hashlib.sha256(canonical).hexdigest(),
    )


def read_audit_rows(db_path: str) -> list[dict]:
    conn = sqlite3.connect(db_path)
    try:
        cur = conn.execute(
            "SELECT sequence, game_id, action, from_word, to_word, actor_id, reason, at"
            " FROM release_audit ORDER BY sequence ASC"
        )
        columns = [d[0] for d in cur.description]
        return [dict(zip(columns, row)) for row in cur.fetchall()]
    finally:
        conn.close()


def export_sqlite(db_path: str, out_path: str) -> AuditExportManifest:
    """Reads the audit table and writes the export artifact (manifest + rows)."""
    rows = read_audit_rows(db_path)
    manifest = export_rows(rows)
    with open(out_path, "w", encoding="utf-8") as f:
        json.dump({"manifest": asdict(manifest), "rows": rows}, f, sort_keys=True, separators=(",", ":"))
    return manifest
