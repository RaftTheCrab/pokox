"""30-day PII scrub and one-way ledger pseudonymization job (LEG-03 / Privacy Policy Section 5).

Pure-Python core logic so it can be unit-tested without a live database and
wired into any PostgreSQL connection (psycopg/asyncpg) in the scheduled worker.
"""

from __future__ import annotations

import hashlib
import hmac
from dataclasses import dataclass
from datetime import datetime, timedelta, timezone
from typing import Iterable

SCRUB_GRACE_DAYS = 30


@dataclass(frozen=True)
class PendingDeletionRecord:
    """Represents a user account queued for 30-day PII scrubbing."""

    user_id: int
    deletion_requested_at: datetime
    pii_scrubbed_at: datetime | None


@dataclass(frozen=True)
class ScrubAction:
    """Deterministic scrub instruction for a single eligible user."""

    user_id: int
    pseudonym_hash: str
    scrubbed_handle: str
    scrubbed_at: datetime


def compute_pseudonym_hash(user_id: int, salt: bytes) -> str:
    """Compute a one-way HMAC-SHA256 pseudonym for ledger conservation."""
    if not salt:
        raise ValueError("salt must be non-empty")
    digest = hmac.new(salt, str(user_id).encode("utf-8"), hashlib.sha256).hexdigest()
    return f"anon_{digest[:32]}"


def is_scrub_due(record: PendingDeletionRecord, now: datetime) -> bool:
    """Return True when the 30-day grace window has elapsed and PII is unscrubbed."""
    if record.pii_scrubbed_at is not None:
        return False
    requested = record.deletion_requested_at
    if requested.tzinfo is None:
        requested = requested.replace(tzinfo=timezone.utc)
    if now.tzinfo is None:
        now = now.replace(tzinfo=timezone.utc)
    return now - requested >= timedelta(days=SCRUB_GRACE_DAYS)


def plan_pii_scrubs(
    records: Iterable[PendingDeletionRecord],
    *,
    now: datetime,
    salt: bytes,
) -> list[ScrubAction]:
    """Plan deterministic PII scrub + ledger pseudonymization actions for due accounts."""
    actions: list[ScrubAction] = []
    for rec in records:
        if not is_scrub_due(rec, now):
            continue
        pseudo = compute_pseudonym_hash(rec.user_id, salt)
        actions.append(
            ScrubAction(
                user_id=rec.user_id,
                pseudonym_hash=pseudo,
                scrubbed_handle=f"deleted_{pseudo[5:17]}",
                scrubbed_at=now,
            )
        )
    return actions
