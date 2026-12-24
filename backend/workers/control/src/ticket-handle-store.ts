// P4 D3 — Single-use TTL store mapping a portal-minted opaque handle to a
// launch ticket (the Join handoff's server-side half).
//
// The portal mints a cryptographically random handle (>= 32 bytes hex),
// stores the matchmake ticket here through the service-token
// POST /v1/tickets/store, and hands the handle to the client via the
// pokox:// deep link. The client exchanges the handle for the ticket at
// POST /v1/tickets/exchange — one time only: exchange consumes the entry.
// The handle itself carries no secrets (spec-16 deep-link rule); this store
// is the secret's home for its 60-second life.
//
// Same posture as PresenceTtlStore: per-process in-memory, injected clock,
// prune on write and read. The store a durable multi-host deployment swaps
// out sits exactly here.

/** The launch-ticket fields the matchmake route signs and the client verifies. */
export interface StoredLaunchTicket {
  session_id: string;
  slot_id: string;
  game_id: string;
  word_key: string;
  host_addr: string;
  udp_port: number;
  ws_port: number;
  issued_at: number;
  expires_at: number;
  mac: string;
}

interface TicketHandleEntry {
  word: string;
  /** The Firebase uid that minted the handle on the portal; exchange must present it. */
  portal_uid: string;
  ticket: StoredLaunchTicket;
  /** Unix seconds of the upsert — the TTL anchor. */
  stored_at: number;
}

const TTL_SECONDS = 60;
const MAX_TICKET_HANDLES = 50_000;

/** Handles are >= 32 bytes of hex — 64 hex chars or more. */
export function isValidHandle(handle: string): boolean {
  return /^[0-9a-f]{64,}$/.test(handle);
}

export function isStoredLaunchTicket(value: unknown): value is StoredLaunchTicket {
  if (typeof value !== 'object' || value === null) return false;
  const t = value as Record<string, unknown>;
  const strings = ['session_id', 'slot_id', 'game_id', 'word_key', 'host_addr', 'mac'] as const;
  const numbers = ['udp_port', 'ws_port', 'issued_at', 'expires_at'] as const;
  return (
    strings.every((k) => typeof t[k] === 'string' && (t[k] as string).length > 0) &&
    numbers.every((k) => typeof t[k] === 'number' && Number.isFinite(t[k] as number))
  );
}

export class TicketHandleStore {
  private readonly entries = new Map<string, TicketHandleEntry>();
  private readonly ttlSeconds: number;
  private readonly maxEntries: number;
  private readonly now: () => number;
  private lastPruneSec = -Infinity;

  constructor(
    ttlSeconds: number = TTL_SECONDS,
    now: () => number = () => Math.floor(Date.now() / 1000),
    maxEntries: number = MAX_TICKET_HANDLES,
  ) {
    this.ttlSeconds = ttlSeconds;
    this.maxEntries = maxEntries;
    this.now = now;
  }

  upsert(handle: string, word: string, portalUid: string, ticket: StoredLaunchTicket): void {
    const nowSec = this.now();
    if (this.entries.size >= this.maxEntries || nowSec - this.lastPruneSec >= Math.max(5, Math.floor(this.ttlSeconds / 4))) {
      this.prune(nowSec);
    }
    if (!this.entries.has(handle) && this.entries.size >= this.maxEntries) {
      const oldestKey = this.entries.keys().next().value;
      if (oldestKey !== undefined) this.entries.delete(oldestKey);
    }
    this.entries.set(handle, { word, portal_uid: portalUid, ticket, stored_at: nowSec });
  }

  /**
   * Consumes the handle: a hit is returned exactly once. Missing, expired,
   * and already-used handles are indistinguishable from here (all gone) —
   * the route maps the miss to the single 410 the spec pins.
   */
  consume(handle: string): Pick<TicketHandleEntry, 'word' | 'portal_uid' | 'ticket'> | undefined {
    const nowSec = this.now();
    const entry = this.entries.get(handle);
    if (!entry) return undefined;
    this.entries.delete(handle);
    if (nowSec - entry.stored_at > this.ttlSeconds) return undefined;
    return { word: entry.word, portal_uid: entry.portal_uid, ticket: entry.ticket };
  }

  private prune(nowSec: number): void {
    this.lastPruneSec = nowSec;
    for (const [handle, entry] of this.entries) {
      if (nowSec - entry.stored_at > this.ttlSeconds) {
        this.entries.delete(handle);
      }
    }
  }
}
