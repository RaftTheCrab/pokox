// Pure helpers for the launch-ticket proxy route (OD-4 P3 D2).
// Side effects (session lookup, control-plane fetch) stay in the route;
// everything testable lives here.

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
