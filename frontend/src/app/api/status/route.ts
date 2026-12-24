import { NextResponse } from 'next/server';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { publicCacheHeaders, TtlCache } from '@/lib/server/bff-cache';
import {
  getStatusHistory30d,
  recordStatusSample,
  type DailyStatusRecord,
  type StatusHistorySummary,
} from '@/lib/server/status-history';

interface StatusPayload {
  overall: string;
  checkedAt: string;
  controlPlane: 'Operational' | 'Offline';
  latencyMs: number;
  slotCap: number;
  regions: Array<{ id: string; name: string; status: string; ccu: number; cap: number }>;
  history30d: DailyStatusRecord[];
  summary30d: StatusHistorySummary;
}

const statusCache = new TtlCache<StatusPayload>(4);
const STATUS_CACHE_KEY = 'global';
const STATUS_TTL_SEC = 15;

async function probeControlPlane(): Promise<{ state: 'Operational' | 'Offline'; latencyMs: number }> {
  const baseUrl = process.env.POKO_CONTROL_URL?.trim() || 'http://127.0.0.1:8787';
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), 1800);
  const start = performance.now();
  try {
    const res = await fetch(`${baseUrl.replace(/\/$/, '')}/health`, {
      signal: controller.signal,
      cache: 'no-store',
    });
    const latencyMs = Math.max(1, Math.round(performance.now() - start));
    return { state: res.ok ? 'Operational' : 'Offline', latencyMs };
  } catch {
    const latencyMs = Math.max(1, Math.round(performance.now() - start));
    return { state: 'Offline', latencyMs };
  } finally {
    clearTimeout(timeout);
  }
}

export async function GET(req: Request) {
  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const cached = statusCache.get(STATUS_CACHE_KEY);
  if (cached) {
    return NextResponse.json(cached, {
      headers: {
        ...publicCacheHeaders(STATUS_TTL_SEC, 30),
        'X-Cache': 'HIT',
      },
    });
  }

  const probe = await probeControlPlane();
  const now = new Date();
  recordStatusSample(probe.state === 'Operational', probe.latencyMs, now);
  const history = getStatusHistory30d(now);

  const payload: StatusPayload = {
    overall: probe.state === 'Operational' ? 'Operational' : 'Not connected',
    checkedAt: now.toISOString(),
    controlPlane: probe.state,
    latencyMs: probe.latencyMs,
    slotCap: 20,
    regions: [],
    history30d: history.days,
    summary30d: history.summary,
  };

  statusCache.set(STATUS_CACHE_KEY, payload, STATUS_TTL_SEC);

  return NextResponse.json(payload, {
    headers: {
      ...publicCacheHeaders(STATUS_TTL_SEC, 30),
      'X-Cache': 'MISS',
    },
  });
}
