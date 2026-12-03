import sys
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from gdpr_erasure import (  # noqa: E402
    PendingDeletionRecord,
    compute_pseudonym_hash,
    is_scrub_due,
    plan_pii_scrubs,
)


class GdprErasureTests(unittest.TestCase):
    def test_30_day_grace_window(self) -> None:
        now = datetime(2026, 12, 3, 12, 0, tzinfo=timezone.utc)
        not_due = PendingDeletionRecord(
            user_id=101,
            deletion_requested_at=now - timedelta(days=29, hours=23),
            pii_scrubbed_at=None,
        )
        due = PendingDeletionRecord(
            user_id=102,
            deletion_requested_at=now - timedelta(days=30),
            pii_scrubbed_at=None,
        )
        already_done = PendingDeletionRecord(
            user_id=103,
            deletion_requested_at=now - timedelta(days=45),
            pii_scrubbed_at=now - timedelta(days=15),
        )

        self.assertFalse(is_scrub_due(not_due, now))
        self.assertTrue(is_scrub_due(due, now))
        self.assertFalse(is_scrub_due(already_done, now))

    def test_plan_pii_scrubs_produces_deterministic_pseudonym(self) -> None:
        now = datetime(2026, 12, 3, 12, 0, tzinfo=timezone.utc)
        salt = b"pokox-test-ledger-salt"
        records = [
            PendingDeletionRecord(1, now - timedelta(days=10), None),
            PendingDeletionRecord(2, now - timedelta(days=31), None),
        ]

        actions = plan_pii_scrubs(records, now=now, salt=salt)
        self.assertEqual(len(actions), 1)
        self.assertEqual(actions[0].user_id, 2)
        self.assertEqual(actions[0].pseudonym_hash, compute_pseudonym_hash(2, salt))
        self.assertTrue(actions[0].pseudonym_hash.startswith("anon_"))
        self.assertTrue(actions[0].scrubbed_handle.startswith("deleted_"))

    def test_empty_salt_rejected(self) -> None:
        with self.assertRaises(ValueError):
            compute_pseudonym_hash(1, b"")


if __name__ == "__main__":
    unittest.main()
