/**
 * Client-side micro-batch queue for NON-CRITICAL writes (read receipts,
 * preference tweaks, presence pings, recently-played history, telemetry).
 *
 * Never use for critical/financial actions (purchases, trades, join tickets,
 * auth, moderation reports) — those must stay immediate, single-shot, and
 * idempotent.
 *
 * Flushes automatically on whichever happens first:
 *   1. Queue reaches `maxBatchSize` (default: 5)
 *   2. Idle debounce hits `flushDelayMs` (default: 1500ms)
 *   3. Manual `flush()` or `pagehide` beacon flush
 */

export interface WriteBatchOptions<T> {
  /** Max queued items before immediate flush (default: 5). */
  maxBatchSize?: number;
  /** Idle debounce in ms before flushing a partial batch (default: 1500). */
  flushDelayMs?: number;
  /** Async sender invoked with a snapshot of the queued items. */
  send: (items: T[]) => Promise<void> | void;
  /** Optional sendBeacon transport used when flushing on pagehide. */
  sendBeacon?: (items: T[]) => void;
}

export class WriteBatchQueue<T> {
  private readonly maxBatchSize: number;
  private readonly flushDelayMs: number;
  private readonly sendFn: (items: T[]) => Promise<void> | void;
  private readonly sendBeaconFn?: (items: T[]) => void;
  private queue: T[] = [];
  private timer: ReturnType<typeof setTimeout> | null = null;

  constructor(options: WriteBatchOptions<T>) {
    this.maxBatchSize = Math.max(1, options.maxBatchSize ?? 5);
    this.flushDelayMs = Math.max(0, options.flushDelayMs ?? 1500);
    this.sendFn = options.send;
    this.sendBeaconFn = options.sendBeacon;
  }

  get size(): number {
    return this.queue.length;
  }

  enqueue(item: T): void {
    this.queue.push(item);
    if (this.queue.length >= this.maxBatchSize) {
      void this.flush();
      return;
    }
    this.scheduleFlush();
  }

  flush(): void {
    this.clearTimer();
    if (this.queue.length === 0) return;
    const batch = this.queue.splice(0, this.queue.length);
    void this.sendFn(batch);
  }

  flushBeacon(): void {
    this.clearTimer();
    if (this.queue.length === 0) return;
    const batch = this.queue.splice(0, this.queue.length);
    if (this.sendBeaconFn) {
      this.sendBeaconFn(batch);
    } else {
      void this.sendFn(batch);
    }
  }

  dispose(): void {
    this.clearTimer();
    this.queue = [];
  }

  private scheduleFlush(): void {
    if (this.timer !== null) return;
    this.timer = setTimeout(() => {
      this.timer = null;
      this.flush();
    }, this.flushDelayMs);
  }

  private clearTimer(): void {
    if (this.timer !== null) {
      clearTimeout(this.timer);
      this.timer = null;
    }
  }
}
