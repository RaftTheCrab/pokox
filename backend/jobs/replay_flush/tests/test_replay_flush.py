from __future__ import annotations

import json
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
from replay_flush import (  # noqa: E402
    MAX_RING_TICKS,
    RETENTION_SECONDS,
    ReplayTick,
    cleanup_expired_replays,
    flush_ring,
)


class ReplayFlushTests(unittest.TestCase):
    def test_ring_capped_and_retention_preserves_evidence(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            ticks = [ReplayTick(tick=i, state_hash=f"h{i}") for i in range(100)]
            old_normal = flush_ring(root, "sess_old", ticks, now_epoch_s=100, case_evidence=False)
            old_case = flush_ring(root, "sess_case", ticks, now_epoch_s=100, case_evidence=True)

            data = json.loads(old_normal.read_text(encoding="utf-8"))
            self.assertEqual(len(data["ticks"]), MAX_RING_TICKS)
            self.assertEqual(data["ticks"][0]["tick"], 36)

            removed = cleanup_expired_replays(root, now_epoch_s=100 + RETENTION_SECONDS + 10)
            self.assertEqual(removed, [old_normal])
            self.assertFalse(old_normal.exists())
            self.assertTrue(old_case.exists())


if __name__ == "__main__":
    unittest.main()
