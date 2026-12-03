import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from legal_preflight import PublishSubmission, check_publish_legal_preflight  # noqa: E402


class LegalPreflightTests(unittest.TestCase):
    def test_valid_submission_passes(self) -> None:
        sub = PublishSubmission(
            developer_age_tier="adult_18_plus",
            developer_agreement_accepted=True,
            signing_key_registered=True,
            is_first_publish=True,
            account_age_hours=25.0,
            rights_clearance_attested=True,
            protected_domains_server_owned=True,
            is_clicker_or_idle=True,
            activity_mode="varied",
        )
        self.assertEqual(check_publish_legal_preflight(sub), [])

    def test_minor_or_unattested_or_cooldown_blocked(self) -> None:
        sub = PublishSubmission(
            developer_age_tier="teen_13_17",
            developer_agreement_accepted=False,
            signing_key_registered=False,
            is_first_publish=True,
            account_age_hours=2.0,
            rights_clearance_attested=False,
            protected_domains_server_owned=False,
            is_clicker_or_idle=True,
            activity_mode="clicks",
        )
        failures = check_publish_legal_preflight(sub)
        self.assertEqual(len(failures), 7)


if __name__ == "__main__":
    unittest.main()
