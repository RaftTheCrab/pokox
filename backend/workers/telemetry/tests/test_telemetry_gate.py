import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))

from telemetry_gate import sanitize_telemetry_payload  # noqa: E402


class TelemetryGateTests(unittest.TestCase):
    def test_blocks_teens_and_non_opt_in_adults(self) -> None:
        payload = {"crash": "segfault", "email": "user@example.com"}
        self.assertIsNone(sanitize_telemetry_payload(payload, age_tier="teen_13_17", telemetry_opt_in=True))
        self.assertIsNone(sanitize_telemetry_payload(payload, age_tier="adult_18_plus", telemetry_opt_in=False))

    def test_strips_forbidden_fields_for_opt_in_adult(self) -> None:
        payload = {
            "crash": "segfault",
            "chat": "secret",
            "auth_token": "tok_123",
            "positional_history": [1, 2, 3],
            "email": "a@b.com",
        }
        cleaned = sanitize_telemetry_payload(payload, age_tier="adult_18_plus", telemetry_opt_in=True)
        self.assertEqual(cleaned, {"crash": "segfault"})


if __name__ == "__main__":
    unittest.main()
