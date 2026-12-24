'use client';

import Link from 'next/link';
import { useState } from 'react';

const TABS = ['About', 'Store', 'Servers'] as const;
type Tab = (typeof TABS)[number];

interface DetailTabsProps {
  creator: string;
  serverSize: number;
  description: string;
  genre: string;
  tags: string[];
  platforms: string[];
  offlineSupported: boolean;
  serversNote: string;
}

export function DetailTabs({
  creator,
  serverSize,
  description,
  genre,
  tags,
  platforms,
  offlineSupported,
  serversNote,
}: DetailTabsProps) {
  const [tab, setTab] = useState<Tab>('About');

  return (
    <section className="detail-tabs" aria-label="Experience details" style={{ marginTop: '1.75rem' }}>
      <div className="detail-tab-list" role="tablist">
        {TABS.map((t) => (
          <button
            key={t}
            type="button"
            role="tab"
            aria-selected={tab === t}
            className={tab === t ? 'detail-tab active' : 'detail-tab'}
            onClick={() => setTab(t)}
          >
            {t}
          </button>
        ))}
      </div>

      {tab === 'About' && (
        <div className="detail-tab-panel" role="tabpanel" aria-label="About" style={{ gap: '1.5rem' }}>
          <div>
            <h2 style={{ margin: '0 0 0.5rem', fontSize: '1.1rem', fontWeight: 700 }}>Description</h2>
            <p className="about-desc" style={{ color: 'var(--poko-text-muted)' }}>{description}</p>
          </div>

          <div style={{ width: '100%' }}>
            <h2 style={{ margin: '0 0 0.6rem', fontSize: '1.1rem', fontWeight: 700 }}>Information</h2>
            <dl className="detail-info-list" style={{ margin: 0 }}>
              <div className="detail-info-row">
                <dt>Developer</dt>
                <dd>{creator}</dd>
              </div>
              <div className="detail-info-row">
                <dt>Genre</dt>
                <dd>{genre}</dd>
              </div>
              <div className="detail-info-row">
                <dt>Server Size</dt>
                <dd>{serverSize}</dd>
              </div>
              <div className="detail-info-row">
                <dt>Platforms</dt>
                <dd>{platforms.join(', ')}</dd>
              </div>
              <div className="detail-info-row">
                <dt>Offline Play</dt>
                <dd>{offlineSupported ? 'Supported' : 'Requires connection'}</dd>
              </div>
              {tags.length > 0 && (
                <div className="detail-info-row">
                  <dt>Tags</dt>
                  <dd>{tags.join(', ')}</dd>
                </div>
              )}
            </dl>
          </div>
        </div>
      )}

      {tab === 'Store' && (
        <div className="detail-tab-panel" role="tabpanel" aria-label="Store">
          <div
            className="poko-card"
            style={{
              width: '100%',
              borderRadius: 12,
              padding: '1.5rem',
              display: 'flex',
              alignItems: 'center',
              justifyContent: 'space-between',
              flexWrap: 'wrap',
              gap: '0.75rem',
            }}
          >
            <p className="servers-sub" style={{ margin: 0 }}>
              No passes or items have been added for this experience yet.
            </p>
            <Link href="/store" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
              Browse Marketplace
            </Link>
          </div>
        </div>
      )}

      {tab === 'Servers' && (
        <div className="detail-tab-panel" role="tabpanel" aria-label="Servers">
          <div
            className="poko-card"
            style={{
              width: '100%',
              borderRadius: 12,
              padding: '1.5rem',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.25rem',
            }}
          >
            <p className="servers-note" style={{ margin: 0 }}>{serversNote}</p>
            <p className="servers-sub" style={{ margin: 0 }}>
              Server browsing will appear when live multiplayer hosting is enabled.
            </p>
          </div>
        </div>
      )}
    </section>
  );
}
