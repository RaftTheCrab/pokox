export type DailyStatusState = 'operational' | 'degraded' | 'offline' | 'no-data';

export interface DailyStatusRecord {
  date: string;
  state: DailyStatusState;
  uptimePct: number | null;
  checks: number;
  avgLatencyMs: number | null;
}

export interface StatusHistorySummary {
  uptimePct: number | null;
  trackedDays: number;
  totalChecks: number;
  avgLatencyMs: number | null;
}

interface DayBucket {
  total: number;
  ok: number;
  latencySumMs: number;
}

const MAX_RETAINED_DAYS = 35;
const buckets = new Map<string, DayBucket>();

function toUtcDateKey(date: Date): string {
  return date.toISOString().slice(0, 10);
}

function pruneOldBuckets(): void {
  if (buckets.size <= MAX_RETAINED_DAYS) return;
  const sorted = [...buckets.keys()].sort();
  const excess = sorted.length - MAX_RETAINED_DAYS;
  for (let i = 0; i < excess; i += 1) {
    buckets.delete(sorted[i]);
  }
}

export function recordStatusSample(ok: boolean, latencyMs: number, now: Date = new Date()): void {
  const key = toUtcDateKey(now);
  const existing = buckets.get(key) ?? { total: 0, ok: 0, latencySumMs: 0 };
  existing.total += 1;
  if (ok) existing.ok += 1;
  existing.latencySumMs += Math.max(0, latencyMs);
  buckets.set(key, existing);
  pruneOldBuckets();
}

export function getStatusHistory30d(now: Date = new Date()): {
  days: DailyStatusRecord[];
  summary: StatusHistorySummary;
} {
  const days: DailyStatusRecord[] = [];
  let totalChecks = 0;
  let totalOk = 0;
  let totalLatency = 0;
  let trackedDays = 0;

  for (let offset = 29; offset >= 0; offset -= 1) {
    const d = new Date(Date.UTC(now.getUTCFullYear(), now.getUTCMonth(), now.getUTCDate() - offset));
    const key = toUtcDateKey(d);
    const bucket = buckets.get(key);

    if (!bucket || bucket.total === 0) {
      days.push({
        date: key,
        state: 'no-data',
        uptimePct: null,
        checks: 0,
        avgLatencyMs: null,
      });
      continue;
    }

    const uptimePct = Math.round((bucket.ok / bucket.total) * 1000) / 10;
    const avgLatencyMs = Math.round(bucket.latencySumMs / bucket.total);
    const state: DailyStatusState =
      bucket.ok === bucket.total
        ? 'operational'
        : bucket.ok > 0
          ? 'degraded'
          : 'offline';

    trackedDays += 1;
    totalChecks += bucket.total;
    totalOk += bucket.ok;
    totalLatency += bucket.latencySumMs;

    days.push({
      date: key,
      state,
      uptimePct,
      checks: bucket.total,
      avgLatencyMs,
    });
  }

  return {
    days,
    summary: {
      uptimePct: totalChecks > 0 ? Math.round((totalOk / totalChecks) * 1000) / 10 : null,
      trackedDays,
      totalChecks,
      avgLatencyMs: totalChecks > 0 ? Math.round(totalLatency / totalChecks) : null,
    },
  };
}

export function resetStatusHistoryForTests(): void {
  buckets.clear();
}
