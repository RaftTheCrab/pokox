"""Forceful copyright/DMCA & rule-copy takedown gate (DMCA-Policy.md, 0003_takedowns.sql)."""

from __future__ import annotations

from dataclasses import dataclass

REPEAT_INFRINGER_STRIKE_LIMIT = 3
EXCHANGE_REFUND_BASIS_POINTS = 8500  # last price minus 15%


@dataclass(frozen=True)
class TakedownNotice:
    """Structured takedown request modeled on DMCA 512(c)(3), R.A. 8293, and EU DSA Art. 16."""

    game_id: str
    notice_type: str  # "dmca" | "ph_ra8293" | "eu_dsa" | "court_order" | "rule_copy"
    target_identifier: str  # game ID, word slug, or CID
    claimant_name: str
    claimant_contact: str
    work_identified: str
    signature: str
    good_faith_statement: bool
    accuracy_under_perjury: bool


@dataclass(frozen=True)
class TakedownPlan:
    """Atomic takedown execution plan."""

    game_id: str
    reason: str
    refund_basis_points: int
    invalidate_cdn_cache: bool
    write_audit_event: bool
    developer_sole_liability: bool
    terminate_repeat_infringer: bool


def validate_takedown_notice(notice: TakedownNotice) -> list[str]:
    """Return a list of missing/invalid notice elements; empty list means valid."""
    errors: list[str] = []
    if not notice.game_id.strip():
        errors.append("missing game_id")
    if not notice.target_identifier.strip():
        errors.append("missing target_identifier (game ID, slug, or CID)")

    if notice.notice_type in {"dmca", "ph_ra8293", "eu_dsa"}:
        if not notice.signature.strip():
            errors.append("missing physical or electronic signature")
        if not notice.work_identified.strip():
            errors.append("missing identification of copyrighted work")
        if not notice.claimant_name.strip() or not notice.claimant_contact.strip():
            errors.append("missing claimant contact information")
        if not notice.good_faith_statement:
            errors.append("missing good-faith belief statement")
        if notice.notice_type == "dmca" and not notice.accuracy_under_perjury:
            errors.append("missing accuracy statement under penalty of perjury")
    elif notice.notice_type not in {"court_order", "rule_copy"}:
        errors.append(f"unsupported notice_type: {notice.notice_type}")

    return errors


def build_forceful_takedown_plan(
    notice: TakedownNotice,
    *,
    prior_strikes: int,
) -> TakedownPlan:
    """Validate notice and return an atomic forceful-removal plan."""
    errors = validate_takedown_notice(notice)
    if errors:
        raise ValueError("Invalid takedown notice: " + "; ".join(errors))

    reason_map = {
        "dmca": "dmca",
        "ph_ra8293": "dmca",
        "eu_dsa": "dmca",
        "court_order": "legal_order",
        "rule_copy": "tos_violation",
    }
    return TakedownPlan(
        game_id=notice.game_id,
        reason=reason_map[notice.notice_type],
        refund_basis_points=EXCHANGE_REFUND_BASIS_POINTS,
        invalidate_cdn_cache=True,
        write_audit_event=True,
        developer_sole_liability=True,
        terminate_repeat_infringer=(prior_strikes + 1) >= REPEAT_INFRINGER_STRIKE_LIMIT,
    )
