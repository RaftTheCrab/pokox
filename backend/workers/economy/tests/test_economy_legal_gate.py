import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from economy_legal_gate import (  # noqa: E402
    ExternalSaleListing,
    can_access_exchange,
    can_execute_pokoins_tx,
    validate_external_sale_listing,
)


class EconomyLegalGateTests(unittest.TestCase):
    def test_exchange_and_p2p_rules(self) -> None:
        self.assertFalse(can_access_exchange(age_tier="adult_18_plus", exchange_enabled=False))
        self.assertFalse(can_access_exchange(age_tier="teen_13_17", exchange_enabled=True))
        self.assertTrue(can_access_exchange(age_tier="adult_18_plus", exchange_enabled=True))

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
