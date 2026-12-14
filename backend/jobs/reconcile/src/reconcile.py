from __future__ import annotations

import sqlite3
from dataclasses import dataclass, field


@dataclass(frozen=True)
class LedgerRow:
    tx_id: str
    account_id: str
    delta_pokoins: int


@dataclass
class ReconcileReport:
    ok: bool
    total_delta: int
    row_count: int
    unbalanced_txs: list[str] = field(default_factory=list)


def reconcile_rows(rows: list[LedgerRow]) -> ReconcileReport:
    total = 0
    by_tx: dict[str, int] = {}
    for row in rows:
        total += row.delta_pokoins
        by_tx[row.tx_id] = by_tx.get(row.tx_id, 0) + row.delta_pokoins

    unbalanced = sorted(tx_id for tx_id, s in by_tx.items() if s != 0)
    return ReconcileReport(
        ok=(total == 0 and len(unbalanced) == 0),
        total_delta=total,
        row_count=len(rows),
        unbalanced_txs=unbalanced,
    )


def reconcile_sqlite(db_path: str) -> ReconcileReport:
    conn = sqlite3.connect(db_path)
    try:
        cur = conn.execute(
            "SELECT tx_id, account_id, delta_pokoins FROM local_ledger ORDER BY id ASC"
        )
        rows = [LedgerRow(tx_id=r[0], account_id=r[1], delta_pokoins=int(r[2])) for r in cur.fetchall()]
        return reconcile_rows(rows)
    finally:
        conn.close()
