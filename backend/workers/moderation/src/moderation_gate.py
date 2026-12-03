"""Dual-vote moderation, key hygiene, recusal, and CSAM escalation gate (Moderator-Code-of-Conduct.md)."""

from __future__ import annotations

from dataclasses import dataclass
from datetime import datetime, timedelta

DAILY_REPORT_CEILING = 100
CLAIM_TIMEOUT_HOURS = 2
KEY_TTL_HOURS = 24


@dataclass(frozen=True)
class ModerationVote:
    """Represents a moderator claim or approval vote."""

    moderator_id: str
    key_id: str
    key_issued_at: datetime
    key_already_used: bool
    voted_at: datetime
    daily_cases_handled: int


@dataclass(frozen=True)
class ModerationCaseInput:
    """Case metadata for evaluating punitive enforcement eligibility."""

    case_id: str
    category: str  # e.g., "harassment", "cheating", "csam", "copyright_copy"
    target_user_id: str
    target_developer_id: str | None
    claimed_at: datetime
    claim_vote: ModerationVote
    approval_vote: ModerationVote


@dataclass(frozen=True)
class ModerationDecision:
    """Validated enforcement outcome."""

    case_id: str
    approved: bool
    requires_mandatory_csam_report: bool
    reason_code: str


def _validate_vote(vote: ModerationVote, case: ModerationCaseInput, role: str) -> None:
    if vote.key_already_used:
        raise ValueError(f"{role} key {vote.key_id} has already been spent")
    if vote.voted_at - vote.key_issued_at > timedelta(hours=KEY_TTL_HOURS):
        raise ValueError(f"{role} key {vote.key_id} expired (>24h)")
    if vote.daily_cases_handled >= DAILY_REPORT_CEILING:
        raise ValueError(f"{role} moderator {vote.moderator_id} exceeded daily ceiling ({DAILY_REPORT_CEILING})")
    if vote.moderator_id == case.target_user_id or (
        case.target_developer_id is not None and vote.moderator_id == case.target_developer_id
    ):
        raise ValueError(f"{role} moderator {vote.moderator_id} must recuse (conflict of interest)")


def evaluate_punitive_action(case: ModerationCaseInput) -> ModerationDecision:
    """Verify dual-vote independence, key hygiene, timeout, and CSAM escalation."""
    _validate_vote(case.claim_vote, case, "claim")
    _validate_vote(case.approval_vote, case, "approval")

    if case.claim_vote.moderator_id == case.approval_vote.moderator_id:
        raise ValueError("Dual-vote rule requires two distinct moderators")
    if case.claim_vote.key_id == case.approval_vote.key_id:
        raise ValueError("Claim and approval cannot originate from the same key")
    if case.approval_vote.voted_at - case.claimed_at > timedelta(hours=CLAIM_TIMEOUT_HOURS):
        raise ValueError("Claim timed out (>2h); case must return to Open status")

    is_csam = case.category.lower() == "csam"
    return ModerationDecision(
        case_id=case.case_id,
        approved=True,
        requires_mandatory_csam_report=is_csam,
        reason_code=f"MOD_{case.category.upper()}",
    )
