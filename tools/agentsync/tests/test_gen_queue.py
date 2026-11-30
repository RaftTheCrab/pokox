"""Table-driven pin for the queue generator's progress-note rule.

The queue decides "already landed" from prose in docs/plan/02-work-queue.md, so
the rule has to read a completion claim out of a note and refuse a negated one:
miss the claim and a finished row is offered as ready again, read a denial as a
claim and an unfinished row drops off the board.

tools/ and tools/agentsync/ carry no __init__.py, so gen_queue is loaded by path
instead of imported as a package.
"""

import importlib.util
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[3]
GEN_QUEUE = ROOT / "tools" / "agentsync" / "gen_queue.py"
PLAN_DOC = ROOT / "docs" / "plan" / "02-work-queue.md"


def load_gen_queue():
    spec = importlib.util.spec_from_file_location("gen_queue_under_test", GEN_QUEUE)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


gen_queue = load_gen_queue()


# (note, id expected to be recorded as landed; None means the note claims nothing)
PROGRESS_NOTES = (
    (
        "- **FIX-05:** The D1 migration creates `word_reservations` and its global "
        "`publish` row. Verified in local SQLite tests and a local D1 database.",
        "FIX-05",
    ),
    ("- **LEG-01 and subsequent tasks:** Not implemented or verified in this scaffold.", None),
    ("- **ENG-60:** Depth test remains open.", None),
    ("- **ENG-61:** Never shipped; the pass stayed a prototype.", None),
    ("- **ENG-62:** Quadrant path unimplemented in this scaffold.", None),
    ("- **ENG-63:** Render pass added, target-device acceptance remains open.", "ENG-63"),
)


class ProgressNoteTests(unittest.TestCase):
    def test_notes(self):
        for note, expected in PROGRESS_NOTES:
            with self.subTest(note=note):
                landed = gen_queue.landed_ids(note)
                if expected is None:
                    self.assertEqual(landed, set())
                else:
                    self.assertIn(expected, landed)


class RealPlanTests(unittest.TestCase):
    """The plan doc itself keeps the three rows the rule was tightened for."""

    @classmethod
    def setUpClass(cls):
        cls.landed = gen_queue.landed_ids(PLAN_DOC.read_text(encoding="utf-8"))

    def test_verified_note_lands(self):
        self.assertIn("FIX-05", self.landed)

    def test_negated_note_stays_open(self):
        self.assertNotIn("LEG-01", self.landed)

    def test_open_denial_stays_open(self):
        self.assertNotIn("ENG-04", self.landed)


class BuildRowsTests(unittest.TestCase):
    def test_rows_carry_the_landed_flag(self):
        rows = {
            row["id"]: row
            for row in gen_queue.build_rows(PLAN_DOC.read_text(encoding="utf-8"))
        }
        self.assertTrue(rows["FIX-05"].get("landed"))
        self.assertFalse(rows["LEG-01"].get("landed"))
        self.assertFalse(rows["ENG-04"].get("landed"))


if __name__ == "__main__":
    unittest.main()
