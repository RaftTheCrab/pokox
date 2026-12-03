import sys
import unittest
from datetime import datetime, timedelta, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from moderation_gate import (  # noqa: E402
    ModerationCaseInput,
    ModerationVote,
    evaluate_punitive_action,
)


class ModerationGateTests(unittest.TestCase):
    def setUp(self) -> None:
        self.now = datetime(2026, 12, 3, 12, 0, tzinfo=timezone.utc)

    def _vote(self, mod: str, key: str, *, used: bool = False, mins_ago: int = 10) -> ModerationVote:
        return ModerationVote(
            moderator_id=mod,
            key_id=key,
            key_issued_at=self.now - timedelta(hours=1),
            key_already_used=used,
            voted_at=self.now - timedelta(minutes=mins_ago),
            daily_cases_handled=5,
        )

    def test_dual_vote_csam_triggers_mandatory_report(self) -> None:
        case = ModerationCaseInput(
            case_id="case-1",
            category="csam",
            target_user_id="user-9",
            target_developer_id="dev-9",
            claimed_at=self.now - timedelta(minutes=30),
            claim_vote=self._vote("mod-a", "key-a", mins_ago=30),
            approval_vote=self._vote("mod-b", "key-b", mins_ago=5),
        )
        decision = evaluate_punitive_action(case)
        self.assertTrue(decision.approved)
        self.assertTrue(decision.requires_mandatory_csam_report)
        self.assertEqual(decision.reason_code, "MOD_CSAM")

    def test_same_moderator_or_same_key_rejected(self) -> None:
        case = ModerationCaseInput(
            case_id="case-2",
            category="harassment",
            target_user_id="user-9",
            target_developer_id=None,
            claimed_at=self.now - timedelta(minutes=20),
            claim_vote=self._vote("mod-a", "key-a", mins_ago=20),
            approval_vote=self._vote("mod-a", "key-b", mins_ago=5),
        )
        with self.assertRaises(ValueError):
            evaluate_punitive_action(case)

    def test_conflict_of_interest_requires_recusal(self) -> None:
        case = ModerationCaseInput(
            case_id="case-3",
            category="copyright_copy",
            target_user_id="user-9",
            target_developer_id="mod-b",
            claimed_at=self.now - timedelta(minutes=20),
            claim_vote=self._vote("mod-a", "key-a", mins_ago=20),
            approval_vote=self._vote("mod-b", "key-b", mins_ago=5),
        )
        with self.assertRaises(ValueError):
            evaluate_punitive_action(case)


if __name__ == "__main__":
    unittest.main()
