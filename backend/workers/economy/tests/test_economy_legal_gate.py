import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from economy_legal_gate import (  # noqa: E402
    EXCHANGE_ENABLEMENT,
    ExternalSaleListing,
    can_access_exchange,
    can_execute_pokoins_tx,
    exchange_enabled,
    validate_external_sale_listing,
)


class EconomyLegalGateTests(unittest.TestCase):
    def test_exchange_flip_enabled_18_plus(self) -> None:
        """Spec D2 flip (owner decision 2026-12-20): live behind 18+ step-up.

        The default (flagless) call follows the module's documented enablement:
        an adult is admitted, a minor is still refused.
        """
        self.assertTrue(can_access_exchange(age_tier="adult_18_plus"))
        self.assertFalse(can_access_exchange(age_tier="teen_13_17"))
        self.assertFalse(can_access_exchange(age_tier="unknown"))

    def test_exchange_disable_fails_closed(self) -> None:
        """The enablement flag names the off switch: one line back, closed."""
        self.assertFalse(can_access_exchange(age_tier="adult_18_plus", exchange_enabled_flag=False))
        self.assertFalse(can_access_exchange(age_tier="teen_13_17", exchange_enabled_flag=False))
        # The accessor and the flag must agree in both states.
        self.assertEqual(exchange_enabled(), EXCHANGE_ENABLEMENT == "enabled_18_plus")

    def test_exchange_and_p2p_rules(self) -> None:
        self.assertFalse(can_execute_pokoins_tx(is_p2p_transfer=True, user_tx_count_today=0))
        self.assertFalse(can_execute_pokoins_tx(is_p2p_transfer=False, user_tx_count_today=1000))
        self.assertTrue(can_execute_pokoins_tx(is_p2p_transfer=False, user_tx_count_today=999))

    def test_external_sale_listing_validation(self) -> None:
        good = ExternalSaleListing("developer", True, False, False)
        bad = ExternalSaleListing("pokox", False, True, True)
        self.assertEqual(validate_external_sale_listing(good), [])
        self.assertEqual(len(validate_external_sale_listing(bad)), 4)


if __name__ == "__main__":
    unittest.main()
