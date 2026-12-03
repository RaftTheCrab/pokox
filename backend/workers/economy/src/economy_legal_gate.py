"""Virtual currency, Exchange, and external-sales legal gate (Virtual-Currency & Marketplace Terms)."""

from __future__ import annotations

from dataclasses import dataclass

DAILY_TX_VELOCITY_LIMIT = 1000


@dataclass(frozen=True)
class ExternalSaleListing:
    """Metadata for a developer's external storefront disclosure."""

    seller_of_record: str
    discloses_pokox_not_party: bool
    ties_to_pokoins_purchase_or_cashout: bool
    enables_player_rmt_or_gambling: bool


def can_access_exchange(*, age_tier: str, exchange_enabled: bool) -> bool:
    """Exchange is disabled in v1 and strictly 18+ when enabled."""
    return bool(exchange_enabled) and age_tier == "adult_18_plus"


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
