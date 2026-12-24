// OD-4 P5 D2 — TypeScript mirror of server/economy WashTradeGuard (EXC-06)
// where the live Exchange routes run. A pair that alternates the same share
// between itself at a near-identical price inside 24 hours — or a self-trade —
// is flagged once. Detection parity only: what happens to a finding (the fraud
// case, the listing freeze, the reversal) lives in the exchange store.
//
// window semantics copied from wash_trade.hpp wash_window: build the window
// backwards from the newest trade; each older trade must sit within 24 hours
// of the trade above it and carry the opposite buyer; the price spread across
// the window must stay within 1% of the window's maximum price.

/** wash_trade.hpp kWashTradeMinTrades. */
export const WASH_TRADE_MIN_TRADES = 4;
/** wash_trade.hpp kWashTradeWindowMs. */
export const WASH_TRADE_WINDOW_MS = 24 * 60 * 60 * 1000;
/** wash_trade.hpp kWashTradePriceToleranceMilli — 1.0% of the window's max price. */
export const WASH_TRADE_PRICE_TOLERANCE_MILLI = 10;

/**
 * One settled trade as the guard sees it. Trades arrive oldest→newest.
 * `buyer` is the deciding side: alternation is checked on it, exactly as the
 * C++ guard alternates on buyer.
 */
export interface WashTradeRecord {
  buyer: string;
  priceMilli: number;
  atMs: number;
}

/** The flagged window, or an empty array when the trades stay below threshold. */
export function washWindow(trades: readonly WashTradeRecord[]): WashTradeRecord[] {
  const window: WashTradeRecord[] = [];
  for (let i = trades.length - 1; i >= 0; i--) {
    const trade = trades[i];
    if (window.length === 0) {
      window.push(trade);
      continue;
    }
    const newest = window[window.length - 1];
    if (trade.atMs + WASH_TRADE_WINDOW_MS < newest.atMs) break;
    if (trade.buyer === newest.buyer) break;
    window.push(trade);
  }
  if (window.length < WASH_TRADE_MIN_TRADES) return [];

  let minPrice = window[0].priceMilli;
  let maxPrice = window[0].priceMilli;
  for (const trade of window) {
    minPrice = Math.min(minPrice, trade.priceMilli);
    maxPrice = Math.max(maxPrice, trade.priceMilli);
  }
  if (maxPrice === 0) return [];
  const spreadMilli = ((maxPrice - minPrice) * 1000) / maxPrice;
  if (spreadMilli > WASH_TRADE_PRICE_TOLERANCE_MILLI) return [];
  return window;
}
