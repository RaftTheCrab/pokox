"""Developer publishing legal preflight gate (Developer-Agreement.md § 1 & § 3)."""

from __future__ import annotations

from dataclasses import dataclass

FIRST_PUBLISH_COOLDOWN_HOURS = 24


@dataclass(frozen=True)
class PublishSubmission:
    """Legal and compliance declarations for a game/asset publish request."""

    developer_age_tier: str
    developer_agreement_accepted: bool
    signing_key_registered: bool
    is_first_publish: bool
    account_age_hours: float
    rights_clearance_attested: bool
    protected_domains_server_owned: bool
    is_clicker_or_idle: bool
    activity_mode: str


def check_publish_legal_preflight(sub: PublishSubmission) -> list[str]:
    """Return a list of legal preflight failures; empty list means eligible to publish."""
    failures: list[str] = []
    if sub.developer_age_tier != "adult_18_plus":
        failures.append("developer must be verified 18+ (adult_18_plus)")
    if not sub.developer_agreement_accepted:
        failures.append("Developer Agreement must be accepted")
    if not sub.signing_key_registered:
        failures.append("cryptographic developer signing key required")
    if sub.is_first_publish and sub.account_age_hours < FIRST_PUBLISH_COOLDOWN_HOURS:
        failures.append("24-hour onboarding cooldown has not elapsed")
    if not sub.rights_clearance_attested:
        failures.append("rights clearance and no-copying attestation required")
    if not sub.protected_domains_server_owned:
        failures.append("protected authority domains must remain ServerOwned")
    if sub.is_clicker_or_idle and sub.activity_mode != "varied":
        failures.append("clicker/idle games must declare activityMode='varied'")
    return failures
