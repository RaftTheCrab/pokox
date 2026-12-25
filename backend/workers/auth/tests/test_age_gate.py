import sys
import unittest
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from age_gate import evaluate_age_gate  # noqa: E402


class AgeGateTests(unittest.TestCase):
    def test_under_13_is_offline_guest_only(self) -> None:
        decision = evaluate_age_gate(date(2015, 6, 1), today=date(2026, 12, 3), region_code="PH")
        self.assertEqual(decision.tier, "guest_offline_only")
        self.assertFalse(decision.online_account_allowed)
        self.assertFalse(decision.telemetry_allowed)
        self.assertFalse(decision.exchange_allowed)

    def test_eu_14_year_old_respects_16_consent_threshold(self) -> None:
        decision = evaluate_age_gate(date(2012, 1, 1), today=date(2026, 12, 3), region_code="EU")
        self.assertEqual(decision.consent_threshold, 16)
        self.assertEqual(decision.tier, "guest_offline_only")
        self.assertFalse(decision.online_account_allowed)

    def test_teen_13_17_has_no_telemetry_or_exchange(self) -> None:
        decision = evaluate_age_gate(
            date(2010, 5, 1), today=date(2026, 12, 3), region_code="US", exchange_enabled=True
        )
        self.assertEqual(decision.tier, "teen_13_17")
        self.assertTrue(decision.online_account_allowed)
        self.assertFalse(decision.telemetry_allowed)
        self.assertFalse(decision.exchange_allowed)

    def test_adult_exchange_disabled_in_v1(self) -> None:
        decision = evaluate_age_gate(date(2000, 1, 1), today=date(2026, 12, 3), region_code="PH")
        self.assertEqual(decision.tier, "adult_18_plus")
        self.assertTrue(decision.online_account_allowed)
        self.assertTrue(decision.telemetry_allowed)
        self.assertFalse(decision.exchange_allowed)


if __name__ == "__main__":
    unittest.main()
