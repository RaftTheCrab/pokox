from __future__ import annotations

import json
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "src"))
from reconcile import LedgerRow, reconcile_rows  # noqa: E402


class ReconcileTests(unittest.TestCase):
    def test_balanced_ledger_passes(self) -> None:
        report = reconcile_rows([
            LedgerRow("tx_1", "treasury", -100),
            LedgerRow("tx_1", "u_alice", 100),
            LedgerRow("tx_2", "u_alice", -25),
            LedgerRow("tx_2", "u_bob", 25),
        ])
        self.assertTrue(report.ok)
        self.assertEqual(report.total_delta, 0)
        self.assertEqual(report.unbalanced_txs, [])

    def test_unbalanced_tx_fails_g10(self) -> None:
        report = reconcile_rows([
            LedgerRow("tx_1", "treasury", -100),
            LedgerRow("tx_1", "u_alice", 90),
        ])
        self.assertFalse(report.ok)
        self.assertEqual(report.total_delta, -10)
        self.assertEqual(report.unbalanced_txs, ["tx_1"])


if __name__ == "__main__":
    unittest.main()
