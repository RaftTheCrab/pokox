'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import type { StudioApiKeyMeta } from '@/app/api/studio/keys/route';

const QUICK_ACTIONS = [
  { title: 'Creator Store', desc: 'Models and audio for Studio.', href: '/app/studio/assets' },
  { title: 'Access Keys', desc: 'Publishing API keys.', href: '/app/studio/keys' },
  { title: 'Mute Docs', desc: 'Scripting reference.', href: '/docs?topic=mute' },
  { title: 'Download', desc: 'Windows and Android.', href: '/download' },
];

const LEARN_CARDS = [
  {
    title: 'Mute scripting',
    desc: 'Write gameplay logic in Mute.',
    href: '/docs?topic=mute',
    img: '/images/showcase/arena-preview.png',
  },
  {
    title: 'First scene',
    desc: 'Place meshes, lighting, and test locally.',
    href: '/docs?topic=build',
    img: '/images/showcase/arena-detail.png',
  },
  {
    title: 'Publishing',
    desc: 'Package a .pkx bundle and ship.',
    href: '/docs?topic=faq',
    img: '/images/showcase/goal-pad.png',
  },
];

const PREFLIGHT_GATES = [
  {
    title: 'Mute script check',
    desc: 'Checks declared permissions (net, ui, storage, asset, physics).',
  },
  {
    title: 'Headless test run',
    desc: 'Runs your game for 1,000 ticks to check state sync.',
  },
  {
    title: 'Bundle hash check',
    desc: 'Confirms the .pkx SHA-256 signature before going live.',
  },
];

const UPDATES = [
  {
    tag: 'Studio',
    title: 'Creator Hub is live',
    desc: 'Manage games, Creator Store items, and API keys.',
  },
  {
    tag: 'Store',
    title: 'Two separate stores',
    desc: 'Studio assets live in Creator Store. Avatar items stay in Marketplace.',
  },
  {
    tag: 'Security',
    title: 'Signed bundles',
    desc: 'Uploaded .pkx files are checked before showing up in Discover.',
  },
  {
    tag: 'Mute',
    title: 'Same sim everywhere',
    desc: 'Test gameplay on Windows and Android with matching tick state.',
  },
];

export default function StudioHomePage() {
  const [authenticated, setAuthenticated] = useState(false);
  const [keys, setKeys] = useState<StudioApiKeyMeta[]>([]);
  const [controlPlane, setControlPlane] = useState<'Operational' | 'Offline' | 'Checking'>('Checking');

  useEffect(() => {
    Promise.all([
      fetch('/api/studio/keys', { cache: 'no-store' }).then((r) => r.json() as Promise<{ authenticated: boolean; keys: StudioApiKeyMeta[] }>).catch(() => ({ authenticated: false, keys: [] })),
      fetch('/api/status', { cache: 'no-store' }).then((r) => r.json() as Promise<{ controlPlane?: 'Operational' | 'Offline' }>).catch(() => ({ controlPlane: 'Offline' as const })),
    ]).then(([keysData, statusData]) => {
      setAuthenticated(Boolean(keysData.authenticated));
      setKeys(Array.isArray(keysData.keys) ? keysData.keys : []);
      setControlPlane(statusData.controlPlane === 'Operational' ? 'Operational' : 'Offline');
    });
  }, []);

  return (
    <main className="poko-page" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem' }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Creator Hub</h1>
        <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap' }}>
          <Link href="/app/studio/assets" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
            Creator Store
          </Link>
          <Link href="/download" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
            Download
          </Link>
        </div>
      </div>

      <div className="creator-hub-grid">
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1.75rem', minWidth: 0 }}>
          <section aria-label="Experiences">
            <div className="poko-section-head">
              <h2>Experiences</h2>
              <Link href="/app/studio/keys" className="poko-section-link">
                Manage API keys
              </Link>
            </div>

            {authenticated ? (
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(190px, 1fr))', gap: '0.9rem' }}>
                <div className="poko-card" style={{ padding: '1.1rem 1.2rem' }}>
                  <div style={{ fontSize: '0.78rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Published worlds</div>
                  <div style={{ fontSize: '1.55rem', fontWeight: 800, marginTop: 6 }}>0</div>
                </div>
                <div className="poko-card" style={{ padding: '1.1rem 1.2rem' }}>
                  <div style={{ fontSize: '0.78rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Active access keys</div>
                  <div style={{ fontSize: '1.55rem', fontWeight: 800, marginTop: 6 }}>{keys.length}</div>
                </div>
                <div className="poko-card" style={{ padding: '1rem 1.15rem' }}>
                  <div style={{ fontSize: '0.76rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>Control Plane</div>
                  <div
                    style={{
                      fontSize: '1.1rem',
                      fontWeight: 700,
                      marginTop: 8,
                      color: controlPlane === 'Operational' ? '#34d399' : 'var(--poko-text-muted)',
                    }}
                  >
                    {controlPlane}
                  </div>
                </div>
              </div>
            ) : (
              <div className="poko-card" style={{ padding: '1.25rem 1.4rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1rem' }}>
                <div>
                  <div style={{ fontWeight: 700, fontSize: '0.95rem' }}>Sign in to manage your creations</div>
                  <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 3 }}>
                    Publish .pkx bundles from Poko Studio and manage scoped API keys.
                  </div>
                </div>
                <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
                  Sign In
                </Link>
              </div>
            )}
          </section>

          <section aria-label="Quick actions">
            <div className="poko-section-head">
              <h2>Explore Creator Hub</h2>
            </div>
            <div className="creator-quick-grid">
              {QUICK_ACTIONS.map((item) => (
                <Link key={item.title} href={item.href} className="creator-quick-card">
                  <strong>{item.title}</strong>
                  <span>{item.desc}</span>
                </Link>
              ))}
            </div>
          </section>

          <section aria-label="Learn">
            <div className="poko-section-head">
              <h2>Learn</h2>
              <Link href="/docs" className="poko-section-link">
                All docs
              </Link>
            </div>
            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(220px, 1fr))', gap: '1rem' }}>
              {LEARN_CARDS.map((card) => (
                <Link key={card.title} href={card.href} className="game-tile">
                  <div className="game-tile-thumb">
                    <img src={card.img} alt="" className="game-artwork" />
                  </div>
                  <div className="game-tile-title">{card.title}</div>
                  <div style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)', lineHeight: 1.45 }}>
                    {card.desc}
                  </div>
                </Link>
              ))}
            </div>
          </section>

          <section aria-label="Preflight gates">
            <div className="poko-section-head">
              <h2>Before you publish</h2>
            </div>
            <div className="poko-card" style={{ overflow: 'hidden' }}>
              {PREFLIGHT_GATES.map((gate) => (
                <div key={gate.title} className="settings-row">
                  <div>
                    <div className="settings-row-label">{gate.title}</div>
                    <div className="settings-row-value">{gate.desc}</div>
                  </div>
                </div>
              ))}
            </div>
          </section>
        </div>

        <aside aria-label="Updates" style={{ position: 'sticky', top: 76 }}>
          <div className="poko-section-head">
            <h2>Updates</h2>
            <Link href="/status" className="poko-section-link">
              Status
            </Link>
          </div>
          <div className="poko-card" style={{ overflow: 'hidden' }}>
            {UPDATES.map((item) => (
              <div key={item.title} className="creator-update-item">
                <span className="creator-update-tag">{item.tag}</span>
                <div style={{ fontSize: '0.875rem', fontWeight: 700, lineHeight: 1.3 }}>{item.title}</div>
                <div style={{ fontSize: '0.78rem', color: 'var(--poko-text-muted)', lineHeight: 1.45 }}>{item.desc}</div>
              </div>
            ))}
          </div>
        </aside>
      </div>
    </main>
  );
}
