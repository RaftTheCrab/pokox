from __future__ import annotations

import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
from alerts import MetricsSnapshot, evaluate_alerts  # noqa: E402


class AlertTests(unittest.TestCase):
    def test_healthy_metrics_emit_no_alerts(self) -> None:
        self.assertEqual(evaluate_alerts(MetricsSnapshot()), [])

    def test_sev0_and_sev1_alerts_fire(self) -> None:
        alerts = evaluate_alerts(
            MetricsSnapshot(
                ledger_delta=42,
                slot_wake_failures=2,
                hmac_auth_errors=7,
                max_suspicion_score=55,
            )
        )
        severities = [a.severity for a in alerts]
        self.assertIn("sev0", severities)
        self.assertIn("sev1", severities)
        self.assertIn("sev2", severities)


if __name__ == "__main__":
    unittest.main()
