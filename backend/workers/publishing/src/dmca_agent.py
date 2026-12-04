"""DMCA designated-agent registration gate (DMCA-Policy.md § 1, LEG-04).

Project Poko decided not to register a designated agent: a designation costs
$6 per filing and must be renewed every three years, and without an active
one the section 512(c) safe harbor cannot be claimed. The record of that
decision lives in docs/legal/dmca-agent-registration.json; every launch path
treats any blocker as fatal, so an unregistered or lapsed agent can never be
mistaken for cover.
"""

from __future__ import annotations

import json
from dataclasses import dataclass
from datetime import date
from pathlib import Path

RENEWAL_INTERVAL_YEARS = 3
VALID_STATUSES = ("not_registered", "pending_registration", "registered", "withdrawn")


@dataclass(frozen=True)
class AgentRegistration:
    entity: str
    agent_name: str
    email: str
    country: str
    status: str
    registration_number: str | None = None
    registered_at: str | None = None
    renewal_due_at: str | None = None
    published_on_website: bool = False


def _required(data: dict, field: str) -> str:
    value = data.get(field)
    if not isinstance(value, str) or not value.strip():
        raise ValueError(f"dmca agent registration is missing {field}")
    return value.strip()


def _iso_date(value: str | None, field: str) -> date:
    if not value:
        raise ValueError(f"dmca agent registration is missing {field}")
    try:
        return date.fromisoformat(value)
    except ValueError as exc:
        raise ValueError(f"{field} is not an ISO date: {value}") from exc


def load_agent_registration(text: str) -> AgentRegistration:
    """Parse the registration record; anything malformed fails closed."""
    try:
        data = json.loads(text)
    except json.JSONDecodeError as exc:
        raise ValueError(f"dmca agent registration is not valid JSON: {exc}") from exc
    if not isinstance(data, dict):
        raise ValueError("dmca agent registration must be a JSON object")

    status = _required(data, "status")
    if status not in VALID_STATUSES:
        raise ValueError(f"unknown dmca agent registration status: {status}")
    email = _required(data, "email")
    if "@" not in email:
        raise ValueError("dmca agent registration email is not an address")

    registration = AgentRegistration(
        entity=_required(data, "entity"),
        agent_name=_required(data, "agent_name"),
        email=email,
        country=_required(data, "country"),
        status=status,
        registration_number=data.get("registration_number"),
        registered_at=data.get("registered_at"),
        renewal_due_at=data.get("renewal_due_at"),
        published_on_website=bool(data.get("published_on_website", False)),
    )
    if registration.status == "registered":
        if not registration.registration_number:
            raise ValueError("a registered dmca agent record needs registration_number")
        if _iso_date(registration.renewal_due_at, "renewal_due_at") <= _iso_date(
            registration.registered_at, "registered_at"
        ):
            raise ValueError("renewal_due_at must be after registered_at")
    return registration


def safe_harbor_blockers(registration: AgentRegistration, on_date: date) -> list[str]:
    """Reasons section 512 cover cannot be claimed on `on_date`; empty means clear."""
    if registration.status == "not_registered":
        return [
            "dmca agent is not registered: the project decided not to designate one, so "
            "the section 512(c) safe harbor cannot be claimed (DMCA-Policy.md § 1)"
        ]
    if registration.status == "pending_registration":
        return ["dmca agent registration has not been confirmed with the U.S. Copyright Office"]
    if registration.status == "withdrawn":
        return ["dmca agent registration was withdrawn"]

    blockers: list[str] = []
    if not registration.published_on_website:
        blockers.append(
            "designation is not published on the service website (17 U.S.C. § 512(c)(2))"
        )
    if _iso_date(registration.renewal_due_at, "renewal_due_at") <= on_date:
        blockers.append(
            "dmca agent registration lapsed; renew it in the Copyright Office online "
            f"system (every {RENEWAL_INTERVAL_YEARS} years)"
        )
    return blockers


def blockers_from_file(path: str | Path, on_date: date) -> list[str]:
    """File-backed check: an unreadable or malformed record is itself a blocker."""
    try:
        registration = load_agent_registration(Path(path).read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        return [f"dmca agent registration record is unusable: {exc}"]
    return safe_harbor_blockers(registration, on_date)


def require_safe_harbor(registration: AgentRegistration, on_date: date) -> None:
    """Raise when the designation cannot support section 512 cover on `on_date`."""
    blockers = safe_harbor_blockers(registration, on_date)
    if blockers:
        raise ValueError("; ".join(blockers))
