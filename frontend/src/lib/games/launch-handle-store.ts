// Single-use launch handles (OD-3 D3-portal): after a successful ticket
// request the portal mints a random opaque handle and holds the launch
// ticket for the client to redeem. In-memory and single-host — this is the
// seam a durable / cross-host store replaces: swap mint/consume behind the
// same interface, nothing else changes.
import { randomBytes } from 'node:crypto';
import type { LaunchTicket } from '@/lib/games/ticket';

export interface LaunchHandleEntry {
  ticket: LaunchTicket;
  game_id: string;
  word: string;
  portal_uid: string;
}

const TTL_SECONDS = 60;

interface StoredEntry extends LaunchHandleEntry {
  minted_at: number;
}

function generateHandle(): string {
  return randomBytes(32).toString('hex');
}

/**
 * TTL handle store. Single-use by construction: `consume` deletes the entry
 * it returns, and expired handles read as never-minted.
 */
export class LaunchHandleStore {
  private readonly entries: Map<string, StoredEntry>;
  private readonly ttlSeconds: number;
  private readonly now: () => number;

  constructor(
    ttlSeconds: number = TTL_SECONDS,
    now: () => number = () => Math.floor(Date.now() / 1000),
  ) {
    this.ttlSeconds = ttlSeconds;
    this.now = now;
    this.entries = new Map<string, StoredEntry>();
  }

  /** Registers a fresh handle and returns it (the value handed to the browser). */
  mint(entry: LaunchHandleEntry): string {
    this.prune();
    const handle = generateHandle();
    this.entries.set(handle, { ...entry, minted_at: this.now() });
    return handle;
  }

  /** Returns the entry for a live, unexpired handle — and consumes it. */
  consume(handle: string): LaunchHandleEntry | null {
    const entry = this.entries.get(handle);
    if (!entry) return null;
    this.entries.delete(handle);
    if (this.now() - entry.minted_at > this.ttlSeconds) return null;
    const { minted_at: _mintedAt, ...rest } = entry;
    return rest;
  }

  private prune(): void {
    const nowSec = this.now();
    for (const [handle, entry] of this.entries) {
      if (nowSec - entry.minted_at > this.ttlSeconds) {
        this.entries.delete(handle);
      }
    }
  }
}

/** Single-host portal instance; the route handlers share this one store. */
export const launchHandleStore = new LaunchHandleStore();
