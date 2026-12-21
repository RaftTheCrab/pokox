"""Virtual currency, Exchange, and external-sales legal gate (Virtual-Currency & Marketplace Terms)."""

from __future__ import annotations

from dataclasses import dataclass

DAILY_TX_VELOCITY_LIMIT = 1000

# Exchange enablement (spec D2 of the OD-4 blueprint; owner decision
# 2026-12-20): the legal gate flips from "disabled in v1" to "enabled,
# strictly 18+ with G5 step-up". Flipping back is one line — set this to
# "disabled" and can_access_exchange() refuses every caller (fail closed).
EXCHANGE_ENABLEMENT = "enabled_18_plus"


def exchange_enabled() -> bool:
    """Whether the Exchange is live, per the documented enablement flag."""
    return EXCHANGE_ENABLEMENT == "enabled_18_plus"


@dataclass(frozen=True)
class ExternalSaleListing:
    """Metadata for a developer's external storefront disclosure."""

    seller_of_record: str
    discloses_pokox_not_party: bool
    ties_to_pokoins_purchase_or_cashout: bool
    enables_player_rmt_or_gambling: bool


def can_access_exchange(*, age_tier: str, exchange_enabled_flag: bool | None = None) -> bool:
    """Exchange is strictly 18+ and only live while the enablement flag holds.

    The flag parameter defaults to the module's documented enablement
    (EXCHANGE_ENABLEMENT); passing it explicitly forces the fail-closed path,
    which the tests pin.
    """
    enabled = exchange_enabled() if exchange_enabled_flag is None else exchange_enabled_flag
    return bool(enabled) and age_tier == "adult_18_plus"


def can_execute_pokoins_tx(*, is_p2p_transfer: bool, user_tx_count_today: int) -> bool:
    """Block peer-to-peer Pokoins transfers and enforce 1,000 tx/day velocity cap."""
    if is_p2p_transfer:
        return False
    return user_tx_count_today < DAILY_TX_VELOCITY_LIMIT


def validate_external_sale_listing(listing: ExternalSaleListing) -> list[str]:
    """Validate developer external-sale compliance under Developer Agreement § 6."""
    errors: list[str] = []
    if listing.seller_of_record != "developer":
        errors.append("developer must be the sole seller of record")
    if not listing.discloses_pokox_not_party:
        errors.append("listing must disclose that Project Poko is not a party")
    if listing.ties_to_pokoins_purchase_or_cashout:
        errors.append("external sales cannot buy, mint, or cash out Pokoins")
    if listing.enables_player_rmt_or_gambling:
        errors.append("player-to-player RMT, gambling, and paid lootboxes are prohibited")
    return errors
