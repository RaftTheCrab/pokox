// Pure helpers for the launch-ticket proxy route (OD-4 P3 D2).
// Side effects (session lookup, control-plane fetch) stay in the route;
// everything testable lives here.
import { createHmac } from 'node:crypto';

export interface LaunchTicket {
  session_id: string;
  slot_id: string;
  game_id: string;
  host_addr: string;
  ws_port: number;
  mac: string;
  expires_at: number;
}

const TICKET_FIELDS = [
  'session_id',
  'slot_id',
  'game_id',
  'host_addr',
  'ws_port',
  'mac',
  'expires_at',
] as const;

/**
 * Type-guard over the control plane's matchmake response: every launch-ticket
 * field must be present with the right primitive shape before it is passed
 * through to the browser.
 */
export function isLaunchTicket(value: unknown): value is LaunchTicket {
  if (typeof value !== 'object' || value === null || Array.isArray(value)) return false;
  const record = value as Record<string, unknown>;
  return (
    typeof record.session_id === 'string' &&
    record.session_id.length > 0 &&
    typeof record.slot_id === 'string' &&
    typeof record.game_id === 'string' &&
    typeof record.host_addr === 'string' &&
    typeof record.ws_port === 'number' &&
    Number.isFinite(record.ws_port) &&
    typeof record.mac === 'string' &&
    typeof record.expires_at === 'number'
  );
}

/** The exact wire shape, for tests: every required field and no secret-bearing extras. */
export const LAUNCH_TICKET_FIELDS: readonly string[] = TICKET_FIELDS;

/** Reads the server-only control-plane base URL; null means not configured. */
export function controlPlaneBaseUrl(env: Record<string, string | undefined> = process.env): string | null {
  const url = env.POKOX_CONTROL_URL?.trim();
  return url ? url.replace(/\/+$/, '') : null;
}

/** Builds the control-plane matchmake request; word_key comes from the game catalog row. */
export function buildMatchmakeBody(gameId: string, wordKey: string): { game_id: string; word_key: string } {
  return { game_id: gameId, word_key: wordKey };
}

/**
 * OD-3 D3: the body for the control plane's service-tier POST /v1/tickets/store —
 * the portal mints the opaque handle and registers the launch ticket against it,
 * bound to the Firebase uid that will have to present it at exchange.
 */
export function buildTicketsStoreBody(
  handle: string,
  word: string,
  portalUid: string,
  ticket: LaunchTicket,
): { handle: string; word: string; portal_uid: string; ticket: LaunchTicket } {
  return { handle, word, portal_uid: portalUid, ticket };
}

// OD-2 D1: the control plane now authenticates its callers. The portal is a
// trusted service — it presents the ticketSecret-derived token (spec D1-b,
// A2: one secret, two jobs while the plane is loopback-only). The header
// value is empty when the secret is unset, which the control plane rejects —
// fail-closed, never an open door.
export function serviceTokenHeaders(env: Record<string, string | undefined> = process.env): Record<string, string> {
  const secret = env.POKO_TICKET_SECRET?.trim();
  if (!secret) return {};
  return { 'x-pokox-service-token': createHmac('sha256', secret).update('pokox-control-plane v1').digest('hex') };
}

/**
 * Headers for Web BFF → Control Plane requests. Stamps `x-pokox-surface: web`
 * so the Control Plane policy guard allows shared portal actions while
 * blocking client-only ticket exchange and Studio-only publishing.
 */
export function webControlPlaneHeaders(env: Record<string, string | undefined> = process.env): Record<string, string> {
  return {
    ...serviceTokenHeaders(env),
    'x-pokox-surface': 'web',
  };
}
