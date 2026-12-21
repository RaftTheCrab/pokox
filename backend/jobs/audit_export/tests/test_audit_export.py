from __future__ import annotations

import json
import sqlite3
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
from audit_export import export_rows, export_sqlite  # noqa: E402

# The release_audit shape the export reads — d1 0002's table plus 0006's
# append-only triggers, so the test exercises the real schema files.
SCHEMA_DIR = Path(__file__).resolve().parents[3] / "storage" / "d1" / "schema"


class AuditExportTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.db_path = str(Path(self.tmp.name) / "control.sqlite")
        conn = sqlite3.connect(self.db_path)
        try:
            conn.executescript((SCHEMA_DIR / "0002_release_registry.sql").read_text())
            conn.executescript((SCHEMA_DIR / "0006_release_audit_immutable.sql").read_text())
            conn.execute(
                "INSERT INTO release_audit (game_id, action, from_word, to_word, actor_id, reason, at)"
                " VALUES ('g-1', 'publish', '', 'alpha', 'operator', 'first', 1000)"
            )
            conn.execute(
                "INSERT INTO release_audit (game_id, action, from_word, to_word, actor_id, reason, at)"
                " VALUES ('g-1', 'takedown', 'alpha', '', 'operator', 'tos_violation', 2000)"
            )
            conn.commit()
        finally:
            conn.close()

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_manifest_covers_and_hashes_the_rows(self) -> None:
        rows = [
            {"sequence": 1, "at": 1000},
            {"sequence": 2, "at": 2000},
        ]
        manifest = export_rows(rows)
        self.assertEqual(manifest.covers_from, 1)
        self.assertEqual(manifest.covers_to, 2)
        self.assertEqual(manifest.row_count, 2)
        self.assertRegex(manifest.sha256, r"^[0-9a-f]{64}$")
        # Deterministic: the same rows certify to the same digest...
        self.assertEqual(export_rows(rows).sha256, manifest.sha256)
        # ...and the sequence order is part of the certification: a trail
        # read in a different order is a different (wrong) trail.
        self.assertNotEqual(export_rows(list(reversed(rows))).sha256, manifest.sha256)
        # A different trail certifies differently.
        rows[0]["at"] = 1500
        self.assertNotEqual(export_rows(rows).sha256, manifest.sha256)

    def test_export_emits_the_artifact(self) -> None:
        out_path = str(Path(self.tmp.name) / "audit_export.json")
        manifest = export_sqlite(self.db_path, out_path)
        self.assertEqual((manifest.covers_from, manifest.covers_to, manifest.row_count), (1, 2, 2))
        artifact = json.loads(Path(out_path).read_text())
        self.assertEqual(artifact["manifest"]["sha256"], manifest.sha256)
        self.assertEqual(len(artifact["rows"]), 2)
        self.assertEqual(artifact["rows"][0]["action"], "publish")
        self.assertEqual(artifact["rows"][1]["action"], "takedown")

    def test_export_refuses_an_empty_trail(self) -> None:
        empty_db = str(Path(self.tmp.name) / "empty.sqlite")
        conn = sqlite3.connect(empty_db)
        try:
            conn.executescript((SCHEMA_DIR / "0002_release_registry.sql").read_text())
            conn.executescript((SCHEMA_DIR / "0006_release_audit_immutable.sql").read_text())
        finally:
            conn.close()
        with self.assertRaises(ValueError):
            export_sqlite(empty_db, str(Path(self.tmp.name) / "empty.json"))

    def test_triggers_keep_release_audit_append_only(self) -> None:
        conn = sqlite3.connect(self.db_path)
        try:
            with self.assertRaises(sqlite3.DatabaseError):
                conn.execute("UPDATE release_audit SET reason = 'rewritten'")
            with self.assertRaises(sqlite3.DatabaseError):
                conn.execute("DELETE FROM release_audit")
            conn.commit()
        finally:
            conn.close()


if __name__ == "__main__":
    unittest.main()
