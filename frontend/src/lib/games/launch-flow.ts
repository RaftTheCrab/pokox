// Client-side click-to-launch flow for the Play button (OD-3 D3-portal).
// The side effects — the ticket POST and the protocol navigation — are
// injected or returned as data, never hidden, so the whole flow is testable
// without a browser.
import { buildPokoPlayUri, isValidLaunchHandle } from '@/lib/launcher/protocol';

export type LaunchOutcome =
  | { kind: 'launched'; handle: string; deepLink: string }
  | { kind: 'signed-out' }
  /** The route refused with a human-readable message (no slots, not configured, …). */
  | { kind: 'refused'; message: string }
  | { kind: 'failed'; message: string };

const NETWORK_ERROR_MESSAGE = 'Could not reach the launch service. Check your connection and try again.';
const MALFORMED_ERROR_MESSAGE = 'Launch ticket request failed.';

function isHandlePayload(value: unknown): value is { handle: string } {
  if (typeof value !== 'object' || value === null) return false;
  const handle = (value as { handle?: unknown }).handle;
  return typeof handle === 'string' && isValidLaunchHandle(handle);
}

function errorMessage(payload: unknown): string {
  const error = typeof payload === 'object' && payload !== null ? (payload as { error?: unknown }).error : undefined;
  return typeof error === 'string' && error.length > 0 ? error : MALFORMED_ERROR_MESSAGE;
}

/**
 * Asks the portal for a launch handle for this word. Signed-out clicks keep
 * the 401 path; every other failure comes back as refused/failed with the
 * route's message. Navigation does not happen here — the caller decides.
 */
export async function requestLaunchHandle(word: string, fetchImpl: typeof fetch = fetch): Promise<LaunchOutcome> {
  let res: Response;
  try {
    res = await fetchImpl('/api/play/ticket', {
      method: 'POST',
      headers: { 'content-type': 'application/json' },
      body: JSON.stringify({ word }),
    });
  } catch {
    return { kind: 'failed', message: NETWORK_ERROR_MESSAGE };
  }

  const payload: unknown = await res.json().catch(() => null);
  if (res.status === 401) return { kind: 'signed-out' };
  if (!res.ok) return { kind: 'refused', message: errorMessage(payload) };

  const handle = isHandlePayload(payload) ? payload.handle : null;
  if (!handle) return { kind: 'failed', message: MALFORMED_ERROR_MESSAGE };
  try {
    return { kind: 'launched', handle, deepLink: buildPokoPlayUri(word, handle) };
  } catch {
    return { kind: 'failed', message: MALFORMED_ERROR_MESSAGE };
  }
}
