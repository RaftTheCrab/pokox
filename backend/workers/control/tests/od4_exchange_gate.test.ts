// OD-4 P5 D2 — hermetic unit tests for the Exchange's pure logic and its
// policy-table wiring. Dependency-free (node --test): the DB-backed contract
// that trades through the real routes lives in od4_exchange_db.test.ts and
// self-skips without POKOX_PG_URI.
import assert from 'node:assert/strict';
import test from 'node:test';

import {
  DAILY_TX_VELOCITY_LIMIT,
  EXCHANGE_ENABLEMENT,
  canAccessExchange,
  canExecutePokoinsTx,
  exchangeEnabled,
} from '../src/exchange/legal-gate.ts';
import {
  BREAKER_PERCENT,
  POSITION_CAP_PERCENT,
  breakerCheck,
  exceedsPosition,
  positionCap,
} from '../src/exchange/market-guard.ts';
import {
  WASH_TRADE_MIN_TRADES,
  WASH_TRADE_PRICE_TOLERANCE_MILLI,
  WASH_TRADE_WINDOW_MS,
  washWindow,
  type WashTradeRecord,
} from '../src/exchange/wash-trade.ts';
import {
  TRADE_TRUST_GRANTS_PRIVILEGES,
  TRADE_TRUST_WASH_CEILING,
  reviewPriority,
  tradeTrustBand,
  tradeTrustScore,
  zeroTraderRecord,
} from '../src/exchange/trade-trust.ts';
import { policyFor } from '../src/guard.ts';
import { buildShareSell, splitTax } from '../src/exchange/exchange-store.ts';

const HOUR = 60 * 60 * 1000;
const BASE = 1_700_000_000_000;

function washTrades(buyers: string[], priceMilli = 10_000): WashTradeRecord[] {
  return buyers.map((buyer, i) => ({ buyer, priceMilli, atMs: BASE + i * HOUR }));
}

test('legal gate: the flip admits 18+ adults and only them', () => {
  assert.equal(EXCHANGE_ENABLEMENT, 'enabled_18_plus');
  assert.equal(exchangeEnabled(), true);
  assert.equal(canAccessExchange('adult_18_plus'), null);
  assert.equal(canAccessExchange('teen_13_17'), 'age_restricted');
  // Fail closed: no legal row at all means never verified as adult.
  assert.equal(canAccessExchange(null), 'age_restricted');
});

test('legal gate: the disable switch fails closed', () => {
  assert.equal(canAccessExchange('adult_18_plus', 'disabled'), 'exchange_disabled');
  assert.equal(canAccessExchange('teen_13_17', 'disabled'), 'exchange_disabled');
  assert.equal(canAccessExchange(null, 'disabled'), 'exchange_disabled');
});

test('legal gate: velocity and P2P machine reason codes', () => {
  assert.equal(DAILY_TX_VELOCITY_LIMIT, 1000);
  assert.equal(canExecutePokoinsTx({ isP2pTransfer: true, userTxCountToday: 0 }), 'p2p_transfer_blocked');
  assert.equal(canExecutePokoinsTx({ isP2pTransfer: false, userTxCountToday: 1000 }), 'daily_tx_limit');
  assert.equal(canExecutePokoinsTx({ isP2pTransfer: false, userTxCountToday: 999 }), null);
  // Shares are not currency: a share fill is never a P2P Pokoins transfer.
  assert.equal(canExecutePokoinsTx({ isP2pTransfer: false, userTxCountToday: 0 }), null);
});

test('market guard: breaker reference and ±10% band (EXC-04 parity)', () => {
  assert.equal(BREAKER_PERCENT, 10);
  assert.equal(POSITION_CAP_PERCENT, 5);
  // The first trade of a window sets the reference and always passes.
  assert.equal(breakerCheck(50, 0), null);
  assert.equal(breakerCheck(0, 0), 'bad_price');
  assert.equal(breakerCheck(-1, 0), 'bad_price');
  assert.equal(breakerCheck(1.5, 10), 'bad_price'); // shares are whole
  // Exactly at the band edge passes; a hair beyond trips.
  assert.equal(breakerCheck(110, 100), null);
  assert.equal(breakerCheck(90, 100), null);
  assert.equal(breakerCheck(111, 100), 'breaker_tripped');
  assert.equal(breakerCheck(89, 100), 'breaker_tripped');
});

test('market guard: 5% position cap (EXC-04 parity)', () => {
  assert.equal(positionCap(1_000), 50);
  assert.equal(positionCap(10_000_000), 500_000);
  assert.equal(exceedsPosition(0, 50, 1_000), false);
  assert.equal(exceedsPosition(49, 1, 1_000), false);
  assert.equal(exceedsPosition(49, 2, 1_000), true);
  assert.equal(exceedsPosition(0, 51, 1_000), true);
});

test('wash trade guard: 4 alternating near-equal trades inside 24h (EXC-06 parity)', () => {
  assert.equal(WASH_TRADE_MIN_TRADES, 4);
  assert.equal(WASH_TRADE_WINDOW_MS, 24 * 60 * 60 * 1000);
  assert.equal(WASH_TRADE_PRICE_TOLERANCE_MILLI, 10);
  // Four alternating trades at the same price: flagged.
  assert.equal(washWindow(washTrades(['a', 'b', 'a', 'b'])).length, 4);
  // Three trades: below threshold.
  assert.deepEqual(washWindow(washTrades(['a', 'b', 'a'])), []);
  // Non-alternating (same buyer twice in a row): the window breaks.
  assert.deepEqual(washWindow(washTrades(['a', 'a', 'b', 'a'])), []);
  // Price spread beyond 1%: not a wash pattern.
  const spread = [
    { buyer: 'a', priceMilli: 10_000, atMs: BASE },
    { buyer: 'b', priceMilli: 11_000, atMs: BASE + HOUR },
    { buyer: 'a', priceMilli: 10_000, atMs: BASE + 2 * HOUR },
    { buyer: 'b', priceMilli: 10_000, atMs: BASE + 3 * HOUR },
  ];
  assert.deepEqual(washWindow(spread), []);
  // A 24-hour gap inside the pattern breaks the window.
  const gapped = [
    { buyer: 'a', priceMilli: 10_000, atMs: BASE },
    { buyer: 'b', priceMilli: 10_000, atMs: BASE + 25 * HOUR },
    { buyer: 'a', priceMilli: 10_000, atMs: BASE + 26 * HOUR },
    { buyer: 'b', priceMilli: 10_000, atMs: BASE + 27 * HOUR },
  ];
  assert.deepEqual(washWindow(gapped), []);
});

test('trade trust: review input only, wash ceiling pins the watch band (EXC-08 parity)', () => {
  assert.equal(TRADE_TRUST_GRANTS_PRIVILEGES, false);
  assert.equal(TRADE_TRUST_WASH_CEILING, 39);
  const clean = zeroTraderRecord();
  assert.equal(tradeTrustScore(clean), 50);
  assert.equal(tradeTrustBand(clean), 'standard');

  const washed = { ...zeroTraderRecord(), settledTrades: 400, washFlags: 1 };
  // Volume alone cannot outscore the wash ceiling.
  assert.equal(tradeTrustScore(washed), TRADE_TRUST_WASH_CEILING);
  assert.equal(tradeTrustBand(washed), 'watch');
  // Higher trust = earlier in the review queue.
  assert.equal(reviewPriority(washed), 100 - TRADE_TRUST_WASH_CEILING);
  assert.ok(reviewPriority(washed) > reviewPriority(clean));
  assert.equal(tradeTrustScore({ ...zeroTraderRecord(), moderationSuspended: true }), 0);
});

test('order builder: the 85/15 split conserves (sinks.cpp parity)', () => {
  assert.deepEqual(splitTax(1_000), { kept: 850, tax: 150 });
  assert.deepEqual(splitTax(3), { kept: 3, tax: 0 });
  const rows = buildShareSell({
    sellerAccount: 'player:s1',
    buyerAccount: 'player:b1',
    gross: 1_000,
    orderId: 'o1',
    listingId: 7,
    trade: { game: 'poko-bakery', buyer: 'player:b1', seller: 'player:s1', price_milli: 10_000, quantity: 100, pair: 'p1|p2' },
  });
  assert.equal(rows.length, 3);
  assert.equal(rows.reduce((sum, r) => sum + r.delta, 0), 0);
  assert.equal(rows[0].idemKey, 'share_fill:o1');
  assert.ok(rows[1].idemKey.startsWith('share_fill:o1:'));
  assert.ok(rows[2].idemKey.startsWith('share_fill:o1:'));
  assert.equal(rows[2].account, 'void');
});

test('policy table: exchange routes resolve auth and tier before route code', () => {
  // Mutating trades: verified Firebase claim on the economy tier (30/min).
  for (const route of ['/v1/exchange/list', '/v1/exchange/fill', '/v1/exchange/cancel']) {
    assert.deepEqual(policyFor('POST', route), { auth: 'firebase', tier: 'economy' });
    // The wrong method is an unknown route (the 404 path), never an open door.
    assert.equal(policyFor('GET', route), null);
  }
  // The overturn is an operator action (service token).
  assert.deepEqual(policyFor('POST', '/v1/exchange/unfreeze'), { auth: 'service', tier: 'economy' });
  // The book read is public on the default tier.
  assert.deepEqual(policyFor('GET', '/v1/exchange/book/poko-bakery'), { auth: 'public', tier: 'default' });
  assert.equal(policyFor('GET', '/v1/exchange/book/'), null);
  // Mutating the book is not a route.
  assert.equal(policyFor('POST', '/v1/exchange/book/poko-bakery'), null);
});
