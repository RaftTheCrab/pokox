// In-memory TTL presence table for the single-host demo (OD-4 P3, D2).
// This table is the seam a durable / cross-host presence service replaces:
// swap `upsert`/`get` behind the same interface, nothing else changes.
//
// Plain fields instead of constructor parameter properties: node --test runs
// these files through type stripping (erasable syntax only).

export type PresenceState = 'online' | 'in-game';

export interface PresenceSnapshot {
  user_id: string;
  state: PresenceState;
  game_id: string | null;
  /** Unix seconds of the last push for this user. */
  last_seen: number;
}

const TTL_SECONDS = 60;

/**
 * TTL presence store. Expired rows are evicted on write and on read, so a
 * push is the only thing keeping a user visible.
 */
export class PresenceTtlStore {
  private readonly entries: Map<string, PresenceSnapshot>;
  private readonly ttlSeconds: number;
  private readonly now: () => number;

  constructor(ttlSeconds: number = TTL_SECONDS, now: () => number = () => Math.floor(Date.now() / 1000)) {
    this.ttlSeconds = ttlSeconds;
    this.now = now;
    this.entries = new Map<string, PresenceSnapshot>();
  }

  upsert(userId: string, state: PresenceState, gameId: string | null): PresenceSnapshot {
    const nowSec = this.now();
    this.prune(nowSec);
    const entry: PresenceSnapshot = { user_id: userId, state, game_id: gameId, last_seen: nowSec };
    this.entries.set(userId, entry);
    return { ...entry };
  }

  /** Returns entries for the requested users only; absent users are simply missing (offline). */
  get(userIds: readonly string[]): PresenceSnapshot[] {
    const nowSec = this.now();
    const out: PresenceSnapshot[] = [];
    for (const userId of userIds) {
      const entry = this.entries.get(userId);
      if (entry && nowSec - entry.last_seen <= this.ttlSeconds) {
        out.push({ ...entry });
      } else if (entry) {
        this.entries.delete(userId);
      }
    }
    return out;
  }

  private prune(nowSec: number): void {
    for (const [userId, entry] of this.entries) {
      if (nowSec - entry.last_seen > this.ttlSeconds) {
        this.entries.delete(userId);
      }
    }
  }
}

/**
 * Maps a presence snapshot to the portal FriendEntry vocabulary.
 * The portal's status enum is 'online' | 'playing' | 'offline' — in-game reads as 'playing'.
 */
export function presenceToFriendStatus(entry: PresenceSnapshot | undefined): 'online' | 'playing' | 'offline' {
  if (!entry) return 'offline';
  return entry.state === 'in-game' ? 'playing' : 'online';
}
