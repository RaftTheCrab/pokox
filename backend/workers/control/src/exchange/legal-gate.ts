// OD-4 P5 D2 — TypeScript mirror of backend/workers/economy/src/economy_legal_gate.py
// where the live Exchange routes run. The Python module stays the canonical
// gate; this mirror carries the same two refusal arms (exchange access and
// Pokoins transaction rules) with the machine reason codes the routes return.
//
// Mirror parity: `canAccessExchange` ↔ can_access_exchange,
// `canExecutePokoinsTx` ↔ can_execute_pokoins_tx. The velocity and P2P rules
// gate currency, not shares — a share fill is not a P2P Pokoins transfer, so
// only the velocity arm can refuse on the exchange routes; the P2P reason
// exists for the direct-transfer surface (and is unit-pinned here).

/** Plan 09 §2.2 / economy_legal_gate.py DAILY_TX_VELOCITY_LIMIT. */
export const DAILY_TX_VELOCITY_LIMIT = 1000;

/**
 * Exchange enablement (owner decision 2026-12-20, spec D2): the legal gate
 * flips from "disabled in v1" to "enabled, strictly 18+ with G5 step-up".
 * Flipping back is one line — set this to 'disabled'; every route then
 * refuses with 'exchange_disabled' (fail closed).
 */
export type ExchangeEnablement = 'enabled_18_plus' | 'disabled';
export const EXCHANGE_ENABLEMENT: ExchangeEnablement = 'enabled_18_plus';

export function exchangeEnabled(enablement: ExchangeEnablement = EXCHANGE_ENABLEMENT): boolean {
  return enablement === 'enabled_18_plus';
}

/** user_legal_state.age_tier values (backend migration 0006). */
export type AgeTier = 'teen_13_17' | 'adult_18_plus';

export type ExchangeGateReason = 'exchange_disabled' | 'age_restricted';

/**
 * Null admits the caller; a reason string refuses. Strictly 18+ when live,
 * nothing when the enablement flag is off.
 */
export function canAccessExchange(
  ageTier: AgeTier | null,
  enablement: ExchangeEnablement = EXCHANGE_ENABLEMENT,
): ExchangeGateReason | null {
  if (!exchangeEnabled(enablement)) return 'exchange_disabled';
  return ageTier === 'adult_18_plus' ? null : 'age_restricted';
}

export type CurrencyGateReason = 'p2p_transfer_blocked' | 'daily_tx_limit';

/** Null admits the transaction; a reason string refuses with a mapped code. */
export function canExecutePokoinsTx(input: {
  isP2pTransfer: boolean;
  userTxCountToday: number;
}): CurrencyGateReason | null {
  if (input.isP2pTransfer) return 'p2p_transfer_blocked';
  return input.userTxCountToday < DAILY_TX_VELOCITY_LIMIT ? null : 'daily_tx_limit';
}
