'use client';

import Link from 'next/link';
import { useCallback, useEffect, useState } from 'react';
import type { DailyStatusRecord, StatusHistorySummary } from '@/lib/server/status-history';

interface RegionStatus {
  id: string;
  name: string;
  status: string;
  ccu: number;
  cap: number;
}

interface ServiceGroup {
  id: string;
  group: string;
  items: ReadonlyArray<{ name: string; state: string; ok: boolean }>;
}

const SERVICE_GROUPS: ReadonlyArray<ServiceGroup> = [
  {
    id: 'user',
    group: 'User',
    items: [
      { name: 'Website', state: 'Operational', ok: true },
      { name: 'Sign in', state: 'Operational', ok: true },
      { name: 'Avatar', state: 'Operational', ok: true },
      { name: 'Docs', state: 'Operational', ok: true },
    ],
  },
  {
    id: 'player',
    group: 'Player',
    items: [
      { name: 'Discover', state: 'Operational', ok: true },
      { name: 'Marketplace', state: 'Operational', ok: true },
      { name: 'Friends', state: 'Operational', ok: true },
      { name: 'Game Servers', state: 'No data', ok: false },
    ],
  },
  {
    id: 'creator',
    group: 'Creator',
    items: [
      { name: 'Creator Hub', state: 'Operational', ok: true },
      { name: 'Creator Store', state: 'Operational', ok: true },
      { name: 'Access Keys', state: 'Operational', ok: true },
      { name: 'Releases', state: 'Operational', ok: true },
      { name: 'Catalog API', state: 'Operational', ok: true },
    ],
  },
];

function barColor(state: DailyStatusRecord['state']): string {
  if (state === 'operational') return '#10b981';
  if (state === 'degraded') return '#f59e0b';
  if (state === 'offline') return '#ef4444';
  return 'rgba(208, 217, 251, 0.1)';
}

function stateLabel(state: DailyStatusRecord['state']): string {
  if (state === 'operational') return 'Operational';
  if (state === 'degraded') return 'Degraded';
  if (state === 'offline') return 'Offline';
  return 'No data';
}

function formatDay(dateStr: string): string {
  const [y, m, d] = dateStr.split('-').map(Number);
  if (!y || !m || !d) return dateStr;
  return new Date(Date.UTC(y, m - 1, d)).toLocaleDateString(undefined, {
    month: 'short',
    day: 'numeric',
    timeZone: 'UTC',
  });
}

export default function StatusPage() {
  const [overall, setOverall] = useState('All Systems Operational');
  const [checkedAt, setCheckedAt] = useState<string | null>(null);
  const [latencyMs, setLatencyMs] = useState<number | null>(null);
  const [regions, setRegions] = useState<RegionStatus[]>([]);
  const [history30d, setHistory30d] = useState<DailyStatusRecord[]>([]);
  const [summary30d, setSummary30d] = useState<StatusHistorySummary | null>(null);
  const [hoveredDay, setHoveredDay] = useState<DailyStatusRecord | null>(null);
  const [collapsed, setCollapsed] = useState<Record<string, boolean>>({});
  const [refreshing, setRefreshing] = useState(false);

  const loadStatus = useCallback(async () => {
    setRefreshing(true);
    try {
      const res = await fetch('/api/status', { cache: 'no-store' });
      const data = (await res.json()) as {
        overall: string;
        checkedAt: string;
        latencyMs?: number;
        regions: RegionStatus[];
        history30d?: DailyStatusRecord[];
        summary30d?: StatusHistorySummary;
      };
      setOverall(data.overall === 'Operational' ? 'All Systems Operational' : data.overall);
      setCheckedAt(data.checkedAt);
      setLatencyMs(typeof data.latencyMs === 'number' ? data.latencyMs : null);
      setRegions(Array.isArray(data.regions) ? data.regions : []);
      setHistory30d(Array.isArray(data.history30d) ? data.history30d : []);
      setSummary30d(data.summary30d ?? null);
    } finally {
      setRefreshing(false);
    }
  }, []);

  useEffect(() => {
    loadStatus();
  }, [loadStatus]);

  function toggleGroup(id: string) {
    setCollapsed((prev) => ({ ...prev, [id]: !prev[id] }));
  }

  const isHealthy = overall.toLowerCase().includes('operational');
  const isOffline = overall.toLowerCase().includes('offline') || overall.toLowerCase().includes('not connected');
  const derivedGroupLabel = isHealthy ? 'Operational' : isOffline ? 'Offline' : 'Unknown';
  const derivedGroupColor = isHealthy ? '#34d399' : isOffline ? '#f87171' : 'var(--poko-text-dim)';
  const derivedDotColor = isHealthy ? '#10b981' : isOffline ? '#ef4444' : 'var(--poko-text-dim)';
  const activeDay = hoveredDay ?? (history30d.length > 0 ? history30d[history30d.length - 1] : null);

  return (
    <main
      className="poko-page-narrow"
      style={{
        maxWidth: 760,
        paddingTop: '2.25rem',
        paddingBottom: '3rem',
      }}
    >
      <div
        style={{
          display: 'flex',
          flexDirection: 'column',
          alignItems: 'center',
          gap: '0.45rem',
          marginBottom: '1.5rem',
          textAlign: 'center',
        }}
      >
        <Link
          href="/home"
          aria-label="PokoX"
          style={{
            display: 'inline-flex',
            alignItems: 'center',
            gap: '0.24rem',
            color: 'var(--poko-text)',
            textDecoration: 'none',
          }}
        >
          <img
            src="/images/branding/pokox-logo.svg"
            alt=""
            width={28}
            height={28}
            style={{ display: 'block', marginTop: -1 }}
          />
          <span
            style={{
              fontWeight: 800,
              fontSize: '1.65rem',
              letterSpacing: '0.02em',
              lineHeight: 1,
            }}
          >
            OKOX
          </span>
        </Link>
        <h1 style={{ margin: 0, fontSize: '0.82rem', fontWeight: 500, color: 'var(--poko-text-muted)' }}>
          System Status
        </h1>
      </div>

      {/* Soft tinted operational banner */}
      <div
        role="status"
        style={{
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'space-between',
          flexWrap: 'wrap',
          gap: '0.6rem',
          padding: '0.95rem 1.25rem',
          marginBottom: '1.15rem',
          borderRadius: 14,
          background: isHealthy ? 'rgba(16, 185, 129, 0.12)' : 'var(--poko-surface-elevated)',
          border: isHealthy ? '1px solid rgba(16, 185, 129, 0.28)' : '1px solid var(--poko-border-muted)',
          color: isHealthy ? '#34d399' : 'var(--poko-text)',
        }}
      >
        <span style={{ display: 'inline-flex', alignItems: 'center', gap: '0.6rem', fontWeight: 700, fontSize: '0.95rem' }}>
          <span
            aria-hidden="true"
            style={{
              width: 9,
              height: 9,
              borderRadius: 999,
              background: isHealthy ? '#10b981' : 'var(--poko-text-dim)',
              boxShadow: isHealthy ? '0 0 0 4px rgba(16, 185, 129, 0.18)' : 'none',
            }}
          />
          {isHealthy ? 'All Systems Operational' : overall}
        </span>

        <button
          type="button"
          onClick={loadStatus}
          disabled={refreshing}
          style={{
            background: isHealthy ? 'rgba(16, 185, 129, 0.14)' : 'var(--poko-btn-secondary)',
            border: 0,
            borderRadius: 999,
            padding: '0.3rem 0.7rem',
            color: isHealthy ? '#6ee7b7' : 'var(--poko-text-muted)',
            fontSize: '0.75rem',
            fontWeight: 600,
            cursor: 'pointer',
            opacity: refreshing ? 0.65 : 1,
          }}
        >
          {refreshing
            ? 'Refreshing...'
            : checkedAt
              ? `Updated ${new Date(checkedAt).toLocaleTimeString()}`
              : 'Refresh'}
        </button>
      </div>

      {/* Soft rounded 30-day uptime card */}
      <section
        aria-label="Last 30 days uptime"
        style={{
          background: 'var(--poko-surface)',
          border: '1px solid var(--poko-border-muted)',
          borderRadius: 14,
          padding: '1.1rem 1.35rem',
          marginBottom: '1.15rem',
        }}
      >
        <div
          style={{
            display: 'flex',
            alignItems: 'baseline',
            justifyContent: 'space-between',
            flexWrap: 'wrap',
            gap: '0.5rem',
            marginBottom: '0.75rem',
          }}
        >
          <span style={{ fontWeight: 650, fontSize: '0.92rem' }}>Last 30 Days</span>
          <span style={{ fontSize: '0.79rem', color: 'var(--poko-text-muted)', fontVariantNumeric: 'tabular-nums' }}>
            {activeDay
              ? `${formatDay(activeDay.date)} · ${stateLabel(activeDay.state)}${
                  activeDay.uptimePct !== null ? ` · ${activeDay.uptimePct.toFixed(1)}%` : ''
                }${activeDay.avgLatencyMs !== null ? ` · ${activeDay.avgLatencyMs} ms` : ''}`
              : 'Loading...'}
          </span>
        </div>

        <div
          style={{
            display: 'flex',
            alignItems: 'stretch',
            gap: 4,
            height: 26,
            marginBottom: '0.5rem',
          }}
          onMouseLeave={() => setHoveredDay(null)}
        >
          {(history30d.length > 0
            ? history30d
            : Array.from({ length: 30 }, (_, i) => ({
                date: String(i),
                state: 'no-data' as const,
                uptimePct: null,
                checks: 0,
                avgLatencyMs: null,
              }))
          ).map((day) => {
            const isHovered = hoveredDay?.date === day.date;
            return (
              <button
                key={day.date}
                type="button"
                aria-label={`${formatDay(day.date)}: ${stateLabel(day.state)}${
                  day.uptimePct !== null ? `, ${day.uptimePct.toFixed(1)}%` : ''
                }`}
                onMouseEnter={() => setHoveredDay(day)}
                onFocus={() => setHoveredDay(day)}
                style={{
                  flex: 1,
                  minWidth: 0,
                  height: '100%',
                  padding: 0,
                  border: 0,
                  borderRadius: 4,
                  background: barColor(day.state),
                  opacity: hoveredDay && !isHovered ? 0.5 : 1,
                  transform: isHovered ? 'scaleY(1.12)' : 'none',
                  transition: 'opacity 120ms ease, transform 120ms ease',
                  cursor: 'pointer',
                }}
              />
            );
          })}
        </div>

        <div
          style={{
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'space-between',
            fontSize: '0.73rem',
            color: 'var(--poko-text-dim)',
            marginBottom: '0.9rem',
          }}
        >
          <span>30 days ago</span>
          <span style={{ color: 'var(--poko-text-muted)', fontWeight: 600, fontVariantNumeric: 'tabular-nums' }}>
            {summary30d?.uptimePct !== null && summary30d?.uptimePct !== undefined
              ? `${summary30d.uptimePct.toFixed(1)}% uptime`
              : 'No data yet'}
          </span>
          <span>Today</span>
        </div>

        <div
          style={{
            display: 'grid',
            gridTemplateColumns: 'repeat(3, minmax(0, 1fr))',
            gap: '0.75rem',
            paddingTop: '0.85rem',
            borderTop: '1px solid var(--poko-border-muted)',
          }}
        >
          <div>
            <div style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)' }}>Response time</div>
            <div style={{ fontSize: '0.94rem', fontWeight: 700, marginTop: 2, fontVariantNumeric: 'tabular-nums' }}>
              {latencyMs !== null ? `${latencyMs} ms` : '—'}
            </div>
          </div>
          <div>
            <div style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)' }}>Checks recorded</div>
            <div style={{ fontSize: '0.94rem', fontWeight: 700, marginTop: 2, fontVariantNumeric: 'tabular-nums' }}>
              {summary30d ? summary30d.totalChecks : 0}
            </div>
          </div>
          <div>
            <div style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)' }}>Tracked days</div>
            <div style={{ fontSize: '0.94rem', fontWeight: 700, marginTop: 2, fontVariantNumeric: 'tabular-nums' }}>
              {summary30d ? `${summary30d.trackedDays} / 30` : '0 / 30'}
            </div>
          </div>
        </div>
      </section>

      {/* Soft unified container with collapsible groups */}
      <section
        aria-label="Service status"
        style={{
          background: 'var(--poko-surface)',
          border: '1px solid var(--poko-border-muted)',
          borderRadius: 14,
          overflow: 'hidden',
        }}
      >
        {SERVICE_GROUPS.map((section, idx) => {
          const isOpen = !collapsed[section.id];
          return (
            <div
              key={section.id}
              style={{
                borderTop: idx > 0 ? '1px solid var(--poko-border-muted)' : 'none',
              }}
            >
              <button
                type="button"
                aria-expanded={isOpen}
                onClick={() => toggleGroup(section.id)}
                style={{
                  width: '100%',
                  display: 'flex',
                  alignItems: 'center',
                  justifyContent: 'space-between',
                  padding: '0.9rem 1.35rem',
                  background: 'transparent',
                  border: 0,
                  color: 'var(--poko-text)',
                  fontSize: '0.92rem',
                  fontWeight: 650,
                  cursor: 'pointer',
                  textAlign: 'left',
                }}
              >
                <span style={{ display: 'inline-flex', alignItems: 'center', gap: '0.5rem' }}>
                  <svg
                    width={12}
                    height={12}
                    viewBox="0 0 12 12"
                    fill="none"
                    stroke="currentColor"
                    strokeWidth={1.6}
                    strokeLinecap="round"
                    strokeLinejoin="round"
                    aria-hidden="true"
                    style={{
                      color: 'var(--poko-text-muted)',
                      transform: isOpen ? 'rotate(0deg)' : 'rotate(-90deg)',
                      transition: 'transform 140ms ease',
                    }}
                  >
                    <path d="M2.5 4.5 6 8l3.5-3.5" />
                  </svg>
                  {section.group}
                </span>
                {!isOpen && (
                  <span style={{ fontSize: '0.78rem', fontWeight: 500, color: derivedGroupColor }}>
                    {derivedGroupLabel}
                  </span>
                )}
              </button>

              {isOpen && (
                <div style={{ padding: '0 1.35rem 0.85rem 2.35rem', display: 'flex', flexDirection: 'column', gap: '0.62rem' }}>
                  {section.items.map((item) => {
                    const effectiveOk = item.ok && isHealthy;
                    const effectiveLabel = !item.ok ? item.state : isHealthy ? item.state : derivedGroupLabel;
                    const effectiveColor = !item.ok ? 'var(--poko-text-dim)' : effectiveOk ? '#34d399' : derivedGroupColor;
                    const effectiveDot = !item.ok ? 'var(--poko-text-dim)' : effectiveOk ? '#10b981' : derivedDotColor;
                    return (
                    <div
                      key={`${section.id}-${item.name}`}
                      style={{
                        display: 'flex',
                        alignItems: 'center',
                        justifyContent: 'space-between',
                        gap: '0.75rem',
                        fontSize: '0.85rem',
                        lineHeight: 1.35,
                      }}
                    >
                      <span style={{ color: 'var(--poko-text-muted)' }}>{item.name}</span>
                      <span
                        style={{
                          display: 'inline-flex',
                          alignItems: 'center',
                          gap: '0.4rem',
                          fontSize: '0.8rem',
                          fontWeight: 500,
                          color: effectiveColor,
                          whiteSpace: 'nowrap',
                        }}
                      >
                        <span
                          aria-hidden="true"
                          style={{
                            width: 6,
                            height: 6,
                            borderRadius: 999,
                            background: effectiveDot,
                            opacity: effectiveOk ? 0.9 : 0.75,
                          }}
                        />
                        {effectiveLabel}
                      </span>
                    </div>
                    );
                  })}
                </div>
              )}
            </div>
          );
        })}

        {regions.length > 0 && (
          <div style={{ borderTop: '1px solid var(--poko-border-muted)' }}>
            <div
              style={{
                padding: '0.9rem 1.35rem',
                fontSize: '0.92rem',
                fontWeight: 650,
                color: 'var(--poko-text)',
              }}
            >
              Regions
            </div>
            <div style={{ padding: '0 1.35rem 0.9rem 2.35rem', display: 'flex', flexDirection: 'column', gap: '0.62rem' }}>
              {regions.map((region) => (
                <div
                  key={region.id}
                  style={{
                    display: 'flex',
                    alignItems: 'center',
                    justifyContent: 'space-between',
                    gap: '0.75rem',
                    fontSize: '0.85rem',
                  }}
                >
                  <span style={{ color: 'var(--poko-text-muted)' }}>
                    {region.name} ({region.ccu}/{region.cap})
                  </span>
                  <span
                    style={{
                      display: 'inline-flex',
                      alignItems: 'center',
                      gap: '0.4rem',
                      fontSize: '0.8rem',
                      fontWeight: 500,
                      color: region.status === 'Operational' ? '#34d399' : 'var(--poko-text-dim)',
                    }}
                  >
                    <span
                      aria-hidden="true"
                      style={{
                        width: 6,
                        height: 6,
                        borderRadius: 999,
                        background: region.status === 'Operational' ? '#10b981' : 'var(--poko-text-dim)',
                      }}
                    />
                    {region.status}
                  </span>
                </div>
              ))}
            </div>
          </div>
        )}
      </section>
    </main>
  );
}
