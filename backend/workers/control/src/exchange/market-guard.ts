// OD-4 P5 D2 — TypeScript mirror of server/economy MarketGuard (EXC-04) where
// the live Exchange routes run. The C++ library stays the tested reference
// implementation; these pure functions carry the same thresholds and machine
// reason names (bad_price, breaker_tripped, position_cap) onto the live path.
//
// Secondary trades may not move more than ±10% against the price observed 24
// hours earlier, and no holder may exceed 5% of a game's issued shares.

/** market.hpp kBreakerPercent. */
export const BREAKER_PERCENT = 10;
/** market.hpp kPositionCapPercent. */
export const POSITION_CAP_PERCENT = 5;
/** market.hpp kBreakerWindow — 24 hours, in seconds. */
export const BREAKER_WINDOW_SEC = 24 * 60 * 60;

export type MarketGuardReason = 'bad_price' | 'breaker_tripped';

/**
 * Null admits the trade at `price`; a reason refuses. The reference is the
 * oldest observed trade still inside the 24-hour window, or 0 when none is —
 * the first trade of a window sets the reference and always passes.
 * Integer arithmetic: |price − ref| must stay within ref × 10%.
 */
export function breakerCheck(price: number, reference: number): MarketGuardReason | null {
  if (!Number.isSafeInteger(price) || price <= 0) return 'bad_price';
  if (reference <= 0) return null;
  if (Math.abs(price - reference) * 100 > reference * BREAKER_PERCENT) return 'breaker_tripped';
  return null;
}

/** market.hpp MarketGuard::position_cap — 5% of issued, floored. */
export function positionCap(issued: number): number {
  return Math.floor((issued * POSITION_CAP_PERCENT) / 100);
}

/** market.hpp MarketGuard::exceeds_position — true when held + count would exceed the cap. */
export function exceedsPosition(held: number, count: number, issued: number): boolean {
  return held + count > positionCap(issued);
}
