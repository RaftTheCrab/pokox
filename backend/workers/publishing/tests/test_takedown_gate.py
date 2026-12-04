import json
import sys
import unittest
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from dmca_agent import (  # noqa: E402
    AgentRegistration,
    blockers_from_file,
    load_agent_registration,
    require_safe_harbor,
    safe_harbor_blockers,
)
from takedown_gate import (  # noqa: E402
    EXCHANGE_REFUND_BASIS_POINTS,
    TakedownNotice,
    build_forceful_takedown_plan,
    validate_takedown_notice,
)

RECORD_PATH = Path(__file__).resolve().parents[4] / "docs" / "legal" / "dmca-agent-registration.json"

REGISTERED_RECORD = {
    "entity": "Project Poko (non-profit community project, Philippines)",
    "agent_name": "Project Poko Maintainers",
    "email": "dmca@pokox.dpdns.org",
    "country": "PH",
    "status": "registered",
    "registration_number": "DMCA-1234567",
    "registered_at": "2026-12-10",
    "renewal_due_at": "2029-12-10",
    "published_on_website": True,
}


def registered_record(**overrides: object) -> AgentRegistration:
    return load_agent_registration(json.dumps(dict(REGISTERED_RECORD, **overrides)))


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


class DmcaAgentTests(unittest.TestCase):
    def test_shipped_record_fails_closed_by_decision(self) -> None:
        blockers = blockers_from_file(RECORD_PATH, date(2026, 12, 4))
        self.assertEqual(len(blockers), 1)
        self.assertIn("not registered", blockers[0])
        self.assertIn("decided not to designate", blockers[0])

    def test_shipped_record_is_well_formed(self) -> None:
        registration = load_agent_registration(RECORD_PATH.read_text(encoding="utf-8"))
        self.assertEqual(registration.email, "dmca@pokox.dpdns.org")
        self.assertEqual(registration.status, "not_registered")

    def test_pending_registration_blocks(self) -> None:
        blockers = safe_harbor_blockers(
            registered_record(status="pending_registration"), date(2027, 1, 1)
        )
        self.assertEqual(len(blockers), 1)
        self.assertIn("has not been confirmed", blockers[0])

    def test_registered_and_current_clears_launch(self) -> None:
        registration = registered_record()
        self.assertEqual(safe_harbor_blockers(registration, date(2027, 1, 1)), [])
        require_safe_harbor(registration, date(2027, 1, 1))

    def test_lapsed_registration_blocks_after_three_years(self) -> None:
        registration = registered_record()
        self.assertEqual(safe_harbor_blockers(registration, date(2029, 12, 9)), [])
        blockers = safe_harbor_blockers(registration, date(2029, 12, 10))
        self.assertEqual(len(blockers), 1)
        self.assertIn("lapsed", blockers[0])
        self.assertIn("every 3 years", blockers[0])
        with self.assertRaises(ValueError):
            require_safe_harbor(registration, date(2030, 1, 1))

    def test_withdrawn_registration_blocks(self) -> None:
        blockers = safe_harbor_blockers(registered_record(status="withdrawn"), date(2027, 1, 1))
        self.assertEqual(blockers, ["dmca agent registration was withdrawn"])

    def test_unpublished_designation_blocks(self) -> None:
        blockers = safe_harbor_blockers(
            registered_record(published_on_website=False), date(2027, 1, 1)
        )
        self.assertEqual(len(blockers), 1)
        self.assertIn("service website", blockers[0])

    def test_malformed_record_fails_closed(self) -> None:
        missing = RECORD_PATH.with_name("dmca-agent-registration.missing.json")
        self.assertIn("unusable", blockers_from_file(missing, date(2026, 12, 4))[0])
        with self.assertRaises(ValueError):
            load_agent_registration("{not json")
        with self.assertRaises(ValueError):
            load_agent_registration(json.dumps(dict(REGISTERED_RECORD, status="maybe")))
        with self.assertRaises(ValueError):
            load_agent_registration(json.dumps(dict(REGISTERED_RECORD, registration_number=None)))
        with self.assertRaises(ValueError):
            load_agent_registration(json.dumps(dict(REGISTERED_RECORD, renewal_due_at="soon")))
        with self.assertRaises(ValueError):
            load_agent_registration(
                json.dumps(dict(REGISTERED_RECORD, renewal_due_at="2026-12-10"))
            )


if __name__ == "__main__":
    unittest.main()
