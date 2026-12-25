'use client';

import Link from 'next/link';
import { useEffect, useMemo, useState } from 'react';
import type { StudioApiKeyMeta } from '@/app/api/studio/keys/route';

const TIME_RANGES = ['24h', '7d', '30d', '90d'] as const;
type TimeRange = (typeof TIME_RANGES)[number];

const ANALYTICS_TABS = ['Overview', 'Engagement', 'Acquisition', 'Monetization', 'Performance'] as const;
type AnalyticsTab = (typeof ANALYTICS_TABS)[number];

interface DraftExperience {
  id: string;
  name: string;
  genre: string;
  visibility: 'public' | 'private';
  visits: number;
}

function buildLabels(range: TimeRange): string[] {
  if (range === '24h') return ['00:00', '04:00', '08:00', '12:00', '16:00', '20:00', 'Now'];
  const count = range === '7d' ? 7 : range === '30d' ? 6 : 6;
  const stepDays = range === '7d' ? 1 : range === '30d' ? 6 : 18;
  const labels: string[] = [];
  const now = Date.now();
  for (let i = count - 1; i >= 0; i--) {
    const d = new Date(now - i * stepDays * 86_400_000);
    labels.push(d.toLocaleDateString(undefined, { month: 'short', day: 'numeric' }));
  }
  return labels;
}

function EmptySeriesChart({
  title,
  subtitle,
  labels,
  unit = '',
}: {
  title: string;
  subtitle: string;
  labels: string[];
  unit?: string;
}) {
  return (
    <section
      style={{
        borderRadius: 8,
        background: 'var(--poko-surface)',
        border: '1px solid var(--poko-border-muted)',
        padding: '1.15rem 1.25rem',
        display: 'flex',
        flexDirection: 'column',
        gap: '0.85rem',
        minWidth: 0,
      }}
    >
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'baseline', flexWrap: 'wrap', gap: '0.4rem' }}>
        <div>
          <h3 style={{ margin: 0, fontSize: '0.96rem', fontWeight: 700 }}>{title}</h3>
          <div style={{ fontSize: '0.76rem', color: 'var(--poko-text-dim)', marginTop: 2 }}>{subtitle}</div>
        </div>
        <span style={{ fontSize: '0.74rem', color: 'var(--poko-text-muted)', fontVariantNumeric: 'tabular-nums' }}>
          0{unit}
        </span>
      </div>

      <div style={{ position: 'relative', width: '100%', height: 180 }}>
        <svg
          viewBox="0 0 600 180"
          preserveAspectRatio="none"
          style={{ width: '100%', height: '100%', display: 'block' }}
          role="img"
          aria-label={`${title} chart (no data yet)`}
        >
          {[30, 70, 110, 150].map((y) => (
            <line
              key={y}
              x1="0"
              y1={y}
              x2="600"
              y2={y}
              stroke="var(--poko-border-muted)"
              strokeDasharray="4 4"
              strokeWidth="1"
            />
          ))}
          <line
            x1="0"
            y1="150"
            x2="600"
            y2="150"
            stroke="var(--poko-blue)"
            strokeWidth="2"
            strokeOpacity="0.45"
          />
        </svg>
        <div
          style={{
            position: 'absolute',
            inset: 0,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            pointerEvents: 'none',
          }}
        >
          <span
            style={{
              padding: '0.35rem 0.7rem',
              borderRadius: 6,
              background: 'var(--poko-surface-elevated)',
              fontSize: '0.76rem',
              color: 'var(--poko-text-muted)',
            }}
          >
            No live telemetry yet
          </span>
        </div>
      </div>

      <div
        style={{
          display: 'flex',
          justifyContent: 'space-between',
          fontSize: '0.7rem',
          color: 'var(--poko-text-dim)',
          gap: '0.25rem',
        }}
      >
        {labels.map((label) => (
          <span key={label} style={{ whiteSpace: 'nowrap' }}>
            {label}
          </span>
        ))}
      </div>
    </section>
  );
}

function MetricCard({ label, value, hint }: { label: string; value: string; hint: string }) {
  return (
    <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1rem 1.15rem', minWidth: 0 }}>
      <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>{label}</div>
      <div style={{ fontSize: '1.65rem', fontWeight: 800, marginTop: 4, fontVariantNumeric: 'tabular-nums' }}>{value}</div>
      <div style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)', marginTop: 3 }}>{hint}</div>
    </div>
  );
}

export default function CreatorAnalyticsPage() {
  const [tab, setTab] = useState<AnalyticsTab>('Overview');
  const [range, setRange] = useState<TimeRange>('7d');
  const [selectedExp, setSelectedExp] = useState<string>('all');
  const [drafts, setDrafts] = useState<DraftExperience[]>([]);
  const [keyCount, setKeyCount] = useState(0);
  const [controlPlane, setControlPlane] = useState<'Operational' | 'Offline' | 'Checking'>('Checking');

  useEffect(() => {
    Promise.all([
      fetch('/api/studio/keys', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ keys?: StudioApiKeyMeta[] }>)
        .catch(() => ({ keys: [] })),
      fetch('/api/status', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ controlPlane?: 'Operational' | 'Offline' }>)
        .catch(() => ({ controlPlane: 'Offline' as const })),
      fetch('/api/studio/experiences', { cache: 'no-store' })
        .then((r) => r.json() as Promise<{ experiences?: DraftExperience[] }>)
        .catch(() => ({ experiences: [] })),
    ]).then(([keysData, statusData, expData]) => {
      setKeyCount(Array.isArray(keysData.keys) ? keysData.keys.length : 0);
      setControlPlane(statusData.controlPlane === 'Operational' ? 'Operational' : 'Offline');
      setDrafts(Array.isArray(expData.experiences) ? expData.experiences : []);
    });
  }, []);

  const labels = useMemo(() => buildLabels(range), [range]);

  const activeName = useMemo(() => {
    if (selectedExp === 'all') return 'All Experiences';
    return drafts.find((d) => d.id === selectedExp)?.name ?? 'All Experiences';
  }, [selectedExp, drafts]);

  function handleExportCsv() {
    const rows = [
      ['Experience', 'Range', 'Metric', 'Value'],
      [activeName, range, 'Visits', '0'],
      [activeName, range, 'Concurrent Players', '0'],
      [activeName, range, 'Avg Session Length (min)', '0'],
      [activeName, range, 'Day 1 Retention (%)', '0'],
      [activeName, range, 'Pokoins Earned', '0'],
    ];
    const csv = rows.map((r) => r.map((v) => `"${String(v).replaceAll('"', '""')}"`).join(',')).join('\n');
    const blob = new Blob([csv], { type: 'text/csv;charset=utf-8' });
    const url = URL.createObjectURL(blob);
    const a = document.createElement('a');
    a.href = url;
    a.download = `pokox-analytics-${range}.csv`;
    a.click();
    URL.revokeObjectURL(url);
  }

  return (
    <main
      className="poko-page"
      style={{
        display: 'flex',
        flexDirection: 'column',
        gap: '1.35rem',
        paddingBottom: '5.5rem',
        minWidth: 0,
      }}
    >
      <div className="poko-page-header" style={{ marginBottom: 0, flexWrap: 'wrap', gap: '0.75rem' }}>
        <div style={{ minWidth: 0 }}>
          <h1 className="poko-page-title">Analytics</h1>
          <p className="poko-page-subtitle" style={{ marginTop: 2 }}>
            Track visits, engagement, retention, monetization, and service health.
          </p>
        </div>

        <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap', alignItems: 'center' }}>
          <select
            aria-label="Filter experience"
            className="poko-select"
            value={selectedExp}
            onChange={(e) => setSelectedExp(e.target.value)}
            style={{ height: 34, fontSize: '0.8rem' }}
          >
            <option value="all">All Experiences</option>
            {drafts.map((d) => (
              <option key={d.id} value={d.id}>
                {d.name}
              </option>
            ))}
          </select>

          <div
            role="group"
            aria-label="Time range"
            style={{
              display: 'inline-flex',
              padding: 3,
              borderRadius: 8,
              background: 'var(--poko-surface)',
              border: '1px solid var(--poko-border-muted)',
              gap: 2,
            }}
          >
            {TIME_RANGES.map((r) => {
              const active = range === r;
              return (
                <button
                  key={r}
                  type="button"
                  onClick={() => setRange(r)}
                  style={{
                    height: 28,
                    padding: '0 0.6rem',
                    borderRadius: 6,
                    border: 0,
                    background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                    color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                    fontSize: '0.76rem',
                    fontWeight: 600,
                    cursor: 'pointer',
                  }}
                >
                  {r}
                </button>
              );
            })}
          </div>

          <button type="button" onClick={handleExportCsv} className="poko-btn poko-btn-ghost" style={{ height: 34, fontSize: '0.8rem' }}>
            Export CSV
          </button>
        </div>
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Analytics sections" style={{ marginBottom: 0 }}>
        {ANALYTICS_TABS.map((t) => {
          const active = tab === t;
          return (
            <button
              key={t}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setTab(t)}
              className={active ? 'poko-tab active' : 'poko-tab'}
            >
              {t}
            </button>
          );
        })}
      </div>

      {tab === 'Overview' && (
        <>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(175px, 1fr))', gap: '0.75rem' }}>
            <MetricCard label="Visits" value="0" hint={`${range} · ${activeName}`} />
            <MetricCard label="Peak CCU" value="0" hint="Concurrent players" />
            <MetricCard label="Avg. Session" value="0m" hint="Playtime per visit" />
            <MetricCard label="Like Ratio" value="—" hint="Waiting for votes" />
            <MetricCard label="Pokoins Earned" value="0" hint="85% creator share" />
          </div>

          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(320px, 1fr))', gap: '0.9rem' }}>
            <EmptySeriesChart
              title="Visits"
              subtitle={`Total player joins over the last ${range}`}
              labels={labels}
            />
            <EmptySeriesChart
              title="Concurrent Players (CCU)"
              subtitle="Live players connected at peak intervals"
              labels={labels}
            />
          </div>
        </>
      )}

      {tab === 'Engagement' && (
        <>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(180px, 1fr))', gap: '0.75rem' }}>
            <MetricCard label="Day 1 Retention" value="0%" hint="Returned next day" />
            <MetricCard label="Day 7 Retention" value="0%" hint="Returned after 7 days" />
            <MetricCard label="Avg. Playtime" value="0m" hint="Per unique player" />
            <MetricCard label="Favorites" value="0" hint="Added by players" />
          </div>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(320px, 1fr))', gap: '0.9rem' }}>
            <EmptySeriesChart
              title="Average Session Length"
              subtitle="Minutes played per session"
              labels={labels}
              unit="m"
            />
            <EmptySeriesChart
              title="Retention Curve"
              subtitle="Share of new players who return"
              labels={['Day 1', 'Day 3', 'Day 7', 'Day 14', 'Day 30']}
              unit="%"
            />
          </div>
        </>
      )}

      {tab === 'Acquisition' && (
        <>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(180px, 1fr))', gap: '0.75rem' }}>
            <MetricCard label="Impressions" value="0" hint="Shown in Discover" />
            <MetricCard label="Qualified Play-Through" value="0%" hint="Clicks that launched" />
            <MetricCard label="Friend Joins" value="0" hint="Joined via friends" />
          </div>
          <EmptySeriesChart
            title="Traffic Sources"
            subtitle="Visits from Home, Discover, Search, and Direct links"
            labels={labels}
          />
        </>
      )}

      {tab === 'Monetization' && (
        <>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(180px, 1fr))', gap: '0.75rem' }}>
            <MetricCard label="Gross Revenue" value="0" hint="Total Pokoins spent" />
            <MetricCard label="Creator Share (85%)" value="0" hint="Net earnings" />
            <MetricCard label="Paying Players" value="0" hint="Unique buyers" />
            <MetricCard label="ARPPU" value="0" hint="Avg. per paying user" />
          </div>
          <EmptySeriesChart
            title="Revenue Over Time"
            subtitle="Daily Pokoins earned from experience items and passes"
            labels={labels}
          />
        </>
      )}

      {tab === 'Performance' && (
        <div style={{ display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
          <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(190px, 1fr))', gap: '0.75rem' }}>
            <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1rem 1.15rem' }}>
              <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Publishing API</div>
              <div
                style={{
                  display: 'flex',
                  alignItems: 'center',
                  gap: '0.45rem',
                  fontSize: '1.15rem',
                  fontWeight: 700,
                  marginTop: 10,
                  color: controlPlane === 'Operational' ? 'var(--poko-green)' : 'var(--poko-text-muted)',
                }}
              >
                <span
                  aria-hidden="true"
                  style={{
                    width: 8,
                    height: 8,
                    borderRadius: '50%',
                    background: controlPlane === 'Operational' ? 'var(--poko-green)' : 'var(--poko-text-dim)',
                  }}
                />
                {controlPlane}
              </div>
              <div style={{ fontSize: '0.72rem', color: 'var(--poko-text-dim)', marginTop: 4 }}>Live control-plane check</div>
            </div>
            <MetricCard label="Active API Keys" value={String(keyCount)} hint="Scoped Studio keys" />
            <MetricCard label="Server Tick Target" value="30 Hz" hint="Authoritative host" />
            <MetricCard label="Crash Rate" value="0.0%" hint="No reported crashes" />
          </div>

          <section style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1.15rem 1.25rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.75rem' }}>
            <div>
              <div style={{ fontWeight: 700, fontSize: '0.92rem' }}>Live Service Status</div>
              <div style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                Inspect control plane, WebSocket relay, and CDN uptime.
              </div>
            </div>
            <Link href="/status" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
              View Status Page
            </Link>
          </section>
        </div>
      )}
    </main>
  );
}
