from __future__ import annotations

from dataclasses import dataclass


@dataclass(frozen=True)
class MetricsSnapshot:
    ledger_delta: int = 0
    slot_wake_failures: int = 0
    hmac_auth_errors: int = 0
    max_suspicion_score: int = 0


@dataclass(frozen=True)
class Alert:
    severity: str  # sev0 .. sev3
    code: str
    message: str


def evaluate_alerts(m: MetricsSnapshot) -> list[Alert]:
    alerts: list[Alert] = []
    if m.ledger_delta != 0:
        alerts.append(Alert("sev0", "LEDGER_CONSERVATION_VIOLATION", f"delta={m.ledger_delta}"))
    if m.hmac_auth_errors >= 5:
        alerts.append(Alert("sev1", "HMAC_AUTH_SPIKE", f"errors={m.hmac_auth_errors}"))
    if m.slot_wake_failures >= 2:
        alerts.append(Alert("sev1", "SLOT_WAKE_FAILURE", f"failures={m.slot_wake_failures}"))
    if m.max_suspicion_score >= 50:
        alerts.append(Alert("sev2", "SUSPICION_REVIEW_THRESHOLD", f"score={m.max_suspicion_score}"))
    elif m.max_suspicion_score >= 25:
        alerts.append(Alert("sev3", "SUSPICION_ELEVATED", f"score={m.max_suspicion_score}"))
    return alerts
