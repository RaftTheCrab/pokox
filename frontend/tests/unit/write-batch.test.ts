import { afterEach, describe, expect, it, vi } from 'vitest';
import { WriteBatchQueue } from '@/lib/client/write-batch';

describe('WriteBatchQueue', () => {
  afterEach(() => {
    vi.useRealTimers();
  });

  it('flushes immediately when queue reaches maxBatchSize (5)', () => {
    const sent: number[][] = [];
    const q = new WriteBatchQueue<number>({
      maxBatchSize: 5,
      flushDelayMs: 1500,
      send: (items) => {
        sent.push(items);
      },
    });

    q.enqueue(1);
    q.enqueue(2);
    q.enqueue(3);
    q.enqueue(4);
    expect(sent).toEqual([]);
    expect(q.size).toBe(4);

    q.enqueue(5);
    expect(sent).toEqual([[1, 2, 3, 4, 5]]);
    expect(q.size).toBe(0);
    q.dispose();
  });

  it('flushes a partial batch after flushDelayMs', () => {
    vi.useFakeTimers();
    const sent: string[][] = [];
    const q = new WriteBatchQueue<string>({
      maxBatchSize: 5,
      flushDelayMs: 1500,
      send: (items) => {
        sent.push(items);
      },
    });

    q.enqueue('read:amy');
    q.enqueue('read:bob');
    expect(sent).toEqual([]);

    vi.advanceTimersByTime(1499);
    expect(sent).toEqual([]);

    vi.advanceTimersByTime(1);
    expect(sent).toEqual([['read:amy', 'read:bob']]);
    expect(q.size).toBe(0);
    q.dispose();
  });

  it('uses sendBeacon transport on flushBeacon', () => {
    const send = vi.fn();
    const sendBeacon = vi.fn();
    const q = new WriteBatchQueue<string>({
      maxBatchSize: 5,
      flushDelayMs: 1500,
      send,
      sendBeacon,
    });

    q.enqueue('pref:dark');
    q.flushBeacon();

    expect(send).not.toHaveBeenCalled();
    expect(sendBeacon).toHaveBeenCalledWith(['pref:dark']);
    expect(q.size).toBe(0);
  });
});
