// OD-4 P5 D4 — publish review routing on the wire.
//
// The C++ reference is `server/publishing/include/poko/publishing/review_routing.hpp`
// (PUB-06): tier 0 auto-publishes, every other tier queues. The registry's
// queue state on the wire is the release row's `status` — 'published' or
// 'quarantined' — so "queue" lands as 'quarantined' for tiers 1-3 alike
// (fail-closed: the one available non-live state is used for every tier the
// reference refuses to auto-publish).
//
// Signals come from the publisher's declared body (`review_signals`) while P5
// has no observation pipeline: the only publisher is the operator CLI, which
// omits the field entirely and runs tier 0. The fields mirror ReviewSignals
// 1:1; `first_publish` is derived server-side from the registry, never
// declared — a republish cannot claim to be a first release.

/** Mirrors poko::publishing::kSensitiveCapabilities (MUT-36 bits: net, storage, crypto). */
const SENSITIVE_CAPABILITIES = (1 << 0) | (1 << 2) | (1 << 5);

export type ReviewTier = 'tier0' | 'tier1' | 'tier2' | 'tier3';

export type ReviewReason =
  | 'clean_first_publish'
  | 'clean_update'
  | 'sensitive_capabilities'
  | 'marketplace'
  | 'exchange'
  | 'user_text'
  | 'prior_violation'
  | 'report_spike'
  | 'unclean_submission';

export interface DeclaredReviewSignals {
  clean_scan?: unknown;
  uses_marketplace?: unknown;
  uses_exchange?: unknown;
  stores_user_text?: unknown;
  report_spike?: unknown;
  capabilities?: unknown;
  prior_violations?: unknown;
}

export interface EffectiveReviewSignals {
  clean_scan: boolean;
  uses_marketplace: boolean;
  uses_exchange: boolean;
  stores_user_text: boolean;
  report_spike: boolean;
  capabilities: number;
  prior_violations: number;
  first_publish: boolean;
}

export interface ReviewDecision {
  tier: ReviewTier;
  /** 'auto_publish' only for tier 0 — parity with the C++ ReviewAction. */
  action: 'auto_publish' | 'queue';
  reason: ReviewReason;
}

/**
 * Validates the optional declared `review_signals` body field. Absent →
 * null (the operator's tier-0 default). Any wrong-typed field names itself
 * so the route can answer 400 before any registry write.
 */
export function parseDeclaredReviewSignals(
  value: unknown,
): { ok: true; declared: DeclaredReviewSignals | null } | { ok: false; field: string } {
  if (value === undefined || value === null) return { ok: true, declared: null };
  if (typeof value !== 'object' || Array.isArray(value)) return { ok: false, field: 'review_signals' };
  const raw = value as Record<string, unknown>;
  const declared: DeclaredReviewSignals = {};
  for (const flag of ['clean_scan', 'uses_marketplace', 'uses_exchange', 'stores_user_text', 'report_spike'] as const) {
    if (raw[flag] === undefined) continue;
    if (typeof raw[flag] !== 'boolean') return { ok: false, field: flag };
    declared[flag] = raw[flag];
  }
  for (const count of ['capabilities', 'prior_violations'] as const) {
    if (raw[count] === undefined) continue;
    if (typeof raw[count] !== 'number' || !Number.isInteger(raw[count]) || (raw[count] as number) < 0) {
      return { ok: false, field: count };
    }
    declared[count] = raw[count];
  }
  return { ok: true, declared };
}

/**
 * Pure tier routing — the same precedence as review_routing.hpp's `route`:
 * an unclean scan (tier 3, defense in depth), a report spike or prior
 * violation (tier 3), marketplace / Exchange / user text (tier 2, in that
 * declared order), sensitive capabilities beyond the default grant
 * (tier 1), otherwise tier 0.
 */
export function routeSubmission(signals: EffectiveReviewSignals): ReviewDecision {
  if (!signals.clean_scan) return { tier: 'tier3', action: 'queue', reason: 'unclean_submission' };
  if (signals.report_spike) return { tier: 'tier3', action: 'queue', reason: 'report_spike' };
  if (signals.prior_violations > 0) return { tier: 'tier3', action: 'queue', reason: 'prior_violation' };
  if (signals.uses_marketplace) return { tier: 'tier2', action: 'queue', reason: 'marketplace' };
  if (signals.uses_exchange) return { tier: 'tier2', action: 'queue', reason: 'exchange' };
  if (signals.stores_user_text) return { tier: 'tier2', action: 'queue', reason: 'user_text' };
  if ((signals.capabilities & SENSITIVE_CAPABILITIES) !== 0) {
    return { tier: 'tier1', action: 'queue', reason: 'sensitive_capabilities' };
  }
  return signals.first_publish
    ? { tier: 'tier0', action: 'auto_publish', reason: 'clean_first_publish' }
    : { tier: 'tier0', action: 'auto_publish', reason: 'clean_update' };
}

/** The release-row status the decision lands as: only tier 0 goes live. */
export function releaseStatusFor(decision: ReviewDecision): 'published' | 'quarantined' {
  return decision.action === 'auto_publish' ? 'published' : 'quarantined';
}
