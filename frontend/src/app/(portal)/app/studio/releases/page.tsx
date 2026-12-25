'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { useSession } from '@/components/auth/SessionProvider';
import { SkeletonRows } from '@/components/ui/Skeleton';

interface DownloadManifest {
  version?: string;
  channel?: string;
  platforms?: Array<{
    id?: string;
    label?: string;
    filename?: string;
    sha256?: string;
    available?: boolean;
  }>;
}

export default function StudioReleasesPage() {
  const { authenticated } = useSession();
  const [manifest, setManifest] = useState<DownloadManifest | null>(null);
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    fetch('/api/downloads/latest', { cache: 'no-store' })
      .then((r) => (r.ok ? (r.json() as Promise<DownloadManifest>) : null))
      .then((latest) => {
        setManifest(latest);
      })
      .catch(() => {})
      .finally(() => setLoading(false));
  }, []);

  const platforms = Array.isArray(manifest?.platforms) ? manifest.platforms : [];

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem', paddingBottom: '5.5rem', minWidth: 0 }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Releases</h1>
        <Link href="/download" className="poko-btn poko-btn-ghost">
          Public Downloads
        </Link>
      </div>

      <section aria-label="Experience submissions">
        <div className="poko-section-head">
          <h2>Submissions</h2>
          <Link href="/app/studio/keys" className="poko-section-link">
            Access Keys
          </Link>
        </div>

        {loading ? (
          <SkeletonRows rows={2} label="Loading release history" />
        ) : !authenticated ? (
          <div
            className="poko-card"
            style={{
              borderRadius: 8,
              padding: '1.25rem 1.4rem',
              display: 'flex',
              justifyContent: 'space-between',
              alignItems: 'center',
              flexWrap: 'wrap',
              gap: '1rem',
            }}
          >
            <div>
              <div style={{ fontWeight: 700, fontSize: '0.92rem' }}>Sign in to view your submissions</div>
              <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                Track .pkx bundle review status, SHA-256 manifests, and published versions.
              </div>
            </div>
            <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
              Sign In
            </Link>
          </div>
        ) : (
          <div className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
            <div className="settings-row">
              <div>
                <div className="settings-row-label">No published releases yet</div>
                <div className="settings-row-value">
                  Package a signed .pkx bundle in Poko Studio and upload it with a scoped API key.
                </div>
              </div>
            </div>
          </div>
        )}
      </section>

      <section aria-label="Client channel">
        <div className="poko-section-head">
          <h2>Client Channel</h2>
        </div>
        <div style={{ borderRadius: 8, background: 'var(--poko-surface)', overflow: 'hidden' }}>
          <div className="settings-row">
            <div>
              <div className="settings-row-label">Current release</div>
              <div className="settings-row-value">
                {manifest?.version ? `${manifest.version} (${manifest.channel ?? 'stable'})` : 'No build published yet'}
              </div>
            </div>
            <span
              style={{
                fontSize: '0.72rem',
                fontWeight: 600,
                padding: '0.2rem 0.55rem',
                borderRadius: 999,
                background: manifest?.version ? 'rgba(0, 176, 111, 0.16)' : 'var(--poko-btn-secondary)',
                color: manifest?.version ? 'var(--poko-green)' : 'var(--poko-text-muted)',
              }}
            >
              {manifest?.version ? 'Available' : 'Pending'}
            </span>
          </div>

          {platforms.map((p, idx) => (
            <div key={p.id ?? p.label ?? idx} className="settings-row">
              <div style={{ minWidth: 0 }}>
                <div className="settings-row-label">{p.label ?? p.filename ?? 'Build'}</div>
                <div className="settings-row-value" style={{ fontFamily: 'monospace', wordBreak: 'break-all' }}>
                  {p.sha256 ? `SHA-256: ${p.sha256}` : 'Checksum pending'}
                </div>
              </div>
              <span style={{ fontSize: '0.76rem', color: 'var(--poko-text-muted)', whiteSpace: 'nowrap' }}>
                {p.available ? 'Ready' : 'Unavailable'}
              </span>
            </div>
          ))}
        </div>
      </section>
    </main>
  );
}
