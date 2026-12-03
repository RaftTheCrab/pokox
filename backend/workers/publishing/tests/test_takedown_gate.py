import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from takedown_gate import (  # noqa: E402
    EXCHANGE_REFUND_BASIS_POINTS,
    TakedownNotice,
    build_forceful_takedown_plan,
    validate_takedown_notice,
)


class TakedownGateTests(unittest.TestCase):
    def test_valid_dmca_builds_forceful_takedown_plan(self) -> None:
        notice = TakedownNotice(
            game_id="game-99",
            notice_type="dmca",
            target_identifier="slug-clone-game",
            claimant_name="Original Dev",
            claimant_contact="legal@example.com",
            work_identified="Original Game v1",
            signature="/s/ Original Dev",
            good_faith_statement=True,
            accuracy_under_perjury=True,
        )
        plan = build_forceful_takedown_plan(notice, prior_strikes=2)
        self.assertEqual(plan.reason, "dmca")
        self.assertEqual(plan.refund_basis_points, EXCHANGE_REFUND_BASIS_POINTS)
        self.assertTrue(plan.developer_sole_liability)
        self.assertTrue(plan.invalidate_cdn_cache)
        self.assertTrue(plan.terminate_repeat_infringer)

    def test_incomplete_dmca_notice_is_rejected(self) -> None:
        notice = TakedownNotice(
            game_id="game-99",
            notice_type="dmca",
            target_identifier="slug-clone-game",
            claimant_name="",
            claimant_contact="",
            work_identified="Original Game",
            signature="",
            good_faith_statement=False,
            accuracy_under_perjury=False,
        )
        errors = validate_takedown_notice(notice)
        self.assertGreaterEqual(len(errors), 4)
        with self.assertRaises(ValueError):
            build_forceful_takedown_plan(notice, prior_strikes=0)

    def test_rule_copy_takedown_enforced(self) -> None:
        notice = TakedownNotice(
            game_id="game-77",
            notice_type="rule_copy",
            target_identifier="cid-abc",
            claimant_name="Poko Mod",
            claimant_contact="mod@pokox.dpdns.org",
            work_identified="Copied game",
            signature="mod-dual-vote",
            good_faith_statement=True,
            accuracy_under_perjury=False,
        )
        plan = build_forceful_takedown_plan(notice, prior_strikes=0)
        self.assertEqual(plan.reason, "tos_violation")
        self.assertFalse(plan.terminate_repeat_infringer)


if __name__ == "__main__":
    unittest.main()
