import { beforeEach, describe, expect, it } from 'vitest';
import {
  getStatusHistory30d,
  recordStatusSample,
  resetStatusHistoryForTests,
} from '@/lib/server/status-history';

describe('status-history (30-day uptime tracker)', () => {
  beforeEach(() => {
    resetStatusHistoryForTests();
  });

  it('returns 30 UTC days ending today with no-data defaults', () => {
    const now = new Date('2026-12-22T04:00:00.000Z');
    const result = getStatusHistory30d(now);
    expect(result.days).toHaveLength(30);
    expect(result.days[29].date).toBe('2026-12-22');
    expect(result.days[0].date).toBe('2026-11-23');
    expect(result.summary).toEqual({
      uptimePct: null,
      trackedDays: 0,
      totalChecks: 0,
      avgLatencyMs: null,
    });
  });

  it('aggregates operational, degraded, and offline samples accurately', () => {
    const day1 = new Date('2026-12-20T10:00:00.000Z');
    const day2 = new Date('2026-12-21T10:00:00.000Z');
    const today = new Date('2026-12-22T10:00:00.000Z');

    recordStatusSample(false, 50, day1);
    recordStatusSample(true, 10, day2);
    recordStatusSample(false, 30, day2);
    recordStatusSample(true, 12, today);
    recordStatusSample(true, 8, today);

    const { days, summary } = getStatusHistory30d(today);
    expect(days[27].state).toBe('offline');
    expect(days[27].uptimePct).toBe(0);
    expect(days[28].state).toBe('degraded');
    expect(days[28].uptimePct).toBe(50);
    expect(days[29].state).toBe('operational');
    expect(days[29].uptimePct).toBe(100);
    expect(days[29].avgLatencyMs).toBe(10);

    expect(summary.trackedDays).toBe(3);
    expect(summary.totalChecks).toBe(5);
    expect(summary.uptimePct).toBe(60);
    expect(summary.avgLatencyMs).toBe(22);
  });
});
