'use client';

import { useCallback, useEffect, useState } from 'react';

interface RegionStatus {
  id: string;
  name: string;
  status: string;
  ccu: number;
  cap: number;
}

export default function StatusPage() {
  const [overall, setOverall] = useState('Operational');
  const [checkedAt, setCheckedAt] = useState<string | null>(null);
  const [regions, setRegions] = useState<RegionStatus[]>([]);
  const [refreshing, setRefreshing] = useState(false);

  const loadStatus = useCallback(async () => {
    setRefreshing(true);
    try {
      const res = await fetch('/api/status', { cache: 'no-store' });
      const data = (await res.json()) as {
        overall: string;
        checkedAt: string;
        regions: RegionStatus[];
      };
      setOverall(data.overall);
      setCheckedAt(data.checkedAt);
      setRegions(Array.isArray(data.regions) ? data.regions : []);
    } finally {
      setRefreshing(false);
    }
  }, []);

  useEffect(() => {
    loadStatus();
  }, [loadStatus]);

  return (
    <main style={{ maxWidth: 960, margin: '1.5rem auto', padding: '0 1.25rem' }}>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.75rem', marginBottom: '1.25rem' }}>
        <div>
          <h1 style={{ margin: 0, fontSize: '1.25rem', fontWeight: 800 }}>SERVER STATUS</h1>
          {checkedAt && (
            <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-dim)', marginTop: 4 }}>
              Updated {new Date(checkedAt).toLocaleTimeString()}
            </div>
          )}
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
          <span style={{ fontSize: '0.75rem', color: '#22c55e', fontWeight: 700 }}>
            ● {overall}
          </span>
          <button
            type="button"
            disabled={refreshing}
            onClick={loadStatus}
            className="poko-btn poko-btn-ghost"
            style={{ height: 32, fontSize: '0.75rem' }}
          >
            {refreshing ? 'Checking…' : 'Refresh'}
          </button>
        </div>
      </div>

      <div style={{ display: 'flex', flexDirection: 'column', gap: '0.75rem' }}>
        {regions.map((region) => (
          <section
            key={region.id}
            className="poko-card"
            style={{
              padding: '1.1rem 1.25rem',
              display: 'flex',
              justifyContent: 'space-between',
              alignItems: 'center',
              flexWrap: 'wrap',
              gap: '0.75rem',
            }}
          >
            <div>
              <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>{region.name}</div>
              <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                Slot Cap: {region.ccu} / {region.cap} players
              </div>
            </div>

            <span
              style={{
                fontSize: '0.8125rem',
                fontWeight: 700,
                color: region.status === 'Operational' ? '#22c55e' : 'var(--poko-text-muted)',
              }}
            >
              ● {region.status}
            </span>
          </section>
        ))}
      </div>
    </main>
  );
}
