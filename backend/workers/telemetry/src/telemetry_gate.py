"""Privacy-by-design telemetry gate (Privacy Policy § 3.6 & § 4)."""

from __future__ import annotations

from typing import Any

FORBIDDEN_TELEMETRY_FIELDS = frozenset({
    "chat",
    "chat_message",
    "auth_token",
    "refresh_token",
    "positional_history",
    "email",
    "phone",
})


def is_telemetry_permitted(*, age_tier: str, telemetry_opt_in: bool) -> bool:
    """Permit telemetry only for eligible adult accounts with explicit opt-in."""
    if age_tier != "adult_18_plus":
        return False
    return bool(telemetry_opt_in)


def sanitize_telemetry_payload(
    payload: dict[str, Any],
    *,
    age_tier: str,
    telemetry_opt_in: bool,
) -> dict[str, Any] | None:
    """Return sanitized payload if permitted, or None if telemetry is blocked."""
    if not is_telemetry_permitted(age_tier=age_tier, telemetry_opt_in=telemetry_opt_in):
        return None
    return {
        k: v for k, v in payload.items() if k.lower() not in FORBIDDEN_TELEMETRY_FIELDS
    }
