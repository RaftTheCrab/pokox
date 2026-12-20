// OD-4 P5 D2 — TypeScript mirror of server/economy TradeTrustBook (EXC-08).
// The score is review input only: it orders the moderation review queue and
// never grants or removes a trading privilege, so a low score cannot become a
// silent punishment. Deterministic integer scoring — the same record always
// yields the same score, so a review queue built from it is reproducible from
// stored counters.

/** trade_trust.hpp constants. */
export const TRADE_TRUST_MIN = 0;
export const TRADE_TRUST_MAX = 100;
export const TRADE_TRUST_START = 50;
/** A trader carrying an EXC-06 wash finding never scores above the watch band. */
export const TRADE_TRUST_WASH_CEILING = 39;
/** Privileges come from the spec 09 exchange rules, never from this score. */
export const TRADE_TRUST_GRANTS_PRIVILEGES = false;

export interface TraderRecord {
  settledTrades: number;
  distinctCounterparties: number;
  daysActive: number;
  washFlags: number;
  reversedTrades: number;
  positionCapBreaches: number;
  lockupViolations: number;
  moderationSuspended: boolean;
}

export function zeroTraderRecord(): TraderRecord {
  return {
    settledTrades: 0,
    distinctCounterparties: 0,
    daysActive: 0,
    washFlags: 0,
    reversedTrades: 0,
    positionCapBreaches: 0,
    lockupViolations: 0,
    moderationSuspended: false,
  };
}

export type TradeTrustBand = 'suspended' | 'untrusted' | 'watch' | 'standard' | 'established';

const clamp = (value: number, min: number, max: number): number => Math.min(Math.max(value, min), max);
const nonNegative = (value: number): number => (value < 0 ? 0 : value);

/** Parity with trade_trust.hpp trade_trust_score. */
export function tradeTrustScore(record: TraderRecord): number {
  if (record.moderationSuspended) return TRADE_TRUST_MIN;

  let score = TRADE_TRUST_START;
  score += Math.min(20, Math.floor(nonNegative(record.settledTrades) / 5));
  score += Math.min(15, nonNegative(record.distinctCounterparties));
  score += Math.min(15, Math.floor(nonNegative(record.daysActive) / 7));
  score -= 25 * nonNegative(record.washFlags);
  score -= 10 * nonNegative(record.reversedTrades);
  score -= 10 * nonNegative(record.positionCapBreaches);
  score -= 15 * nonNegative(record.lockupViolations);
  if (record.washFlags > 0) {
    score = Math.min(score, TRADE_TRUST_WASH_CEILING);
  }
  return clamp(score, TRADE_TRUST_MIN, TRADE_TRUST_MAX);
}

/** Parity with trade_trust.hpp trade_trust_band. */
export function tradeTrustBand(record: TraderRecord): TradeTrustBand {
  if (record.moderationSuspended) return 'suspended';
  const score = tradeTrustScore(record);
  if (score < 20) return 'untrusted';
  if (score < 40) return 'watch';
  if (score < 75) return 'standard';
  return 'established';
}

/** Higher comes first in the review queue. */
export function reviewPriority(record: TraderRecord): number {
  return TRADE_TRUST_MAX - tradeTrustScore(record);
}
