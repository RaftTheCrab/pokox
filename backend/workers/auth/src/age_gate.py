"""Server-side age-gate & regional digital-consent enforcement (ToS § 1, Privacy Policy § 3.7).

Client-reported age tiers are never trusted; the server computes the account
tier from birth date + region and enforces v1 restrictions (under-13 offline
Guest Mode only; Exchange disabled in v1; telemetry disabled for minors/guests).
"""

from __future__ import annotations

from dataclasses import dataclass
from datetime import date

# Default regional digital consent ages (years).
# EU Member States range 13-16 under GDPR Art. 8; 16 is the conservative EU default.
REGIONAL_CONSENT_AGE: dict[str, int] = {
    "PH": 13,
    "US": 13,
    "GB": 13,
    "CA": 13,
    "AU": 13,
    "SG": 13,
    "BR": 13,
    "JP": 13,
    "KR": 14,
    "CN": 14,
    "EU": 16,
}


@dataclass(frozen=True)
class AgeGateDecision:
    """Authoritative server-side tier and capability flags."""

    age_years: int
    consent_threshold: int
    tier: str  # "guest_offline_only" | "teen_13_17" | "adult_18_plus"
    online_account_allowed: bool
    telemetry_allowed: bool
    exchange_allowed: bool
    chat_opt_in_default: bool


def calculate_age_years(birth_date: date, today: date) -> int:
    """Compute exact completed years of age."""
    if birth_date > today:
        raise ValueError("birth_date cannot be in the future")
    years = today.year - birth_date.year
    if (today.month, today.day) < (birth_date.month, birth_date.day):
        years -= 1
    return years


def evaluate_age_gate(
    birth_date: date,
    *,
    today: date,
    region_code: str = "PH",
    exchange_enabled: bool = False,
) -> AgeGateDecision:
    """Compute authoritative server-side age tier and capability gates."""
    age = calculate_age_years(birth_date, today)
    threshold = REGIONAL_CONSENT_AGE.get(region_code.upper(), 13)

    if age < threshold:
        return AgeGateDecision(
            age_years=age,
            consent_threshold=threshold,
            tier="guest_offline_only",
            online_account_allowed=False,
            telemetry_allowed=False,
            exchange_allowed=False,
            chat_opt_in_default=False,
        )

    if age < 18:
        return AgeGateDecision(
            age_years=age,
            consent_threshold=threshold,
            tier="teen_13_17",
            online_account_allowed=True,
            telemetry_allowed=False,
            exchange_allowed=False,
            chat_opt_in_default=False,
        )

    return AgeGateDecision(
        age_years=age,
        consent_threshold=threshold,
        tier="adult_18_plus",
        online_account_allowed=True,
        telemetry_allowed=True,  # still requires explicit opt-in
        exchange_allowed=bool(exchange_enabled),
        chat_opt_in_default=False,
    )
