'use client';

import Link from 'next/link';
import { useState } from 'react';

const TABS = ['About', 'Servers', 'Store'] as const;
type Tab = (typeof TABS)[number];

interface DetailTabsProps {
  description: string;
  genre: string;
  tags: string[];
  platforms: string[];
  offlineSupported: boolean;
  serversNote: string;
}

/**
 * OD-2 D3: About / Servers / Store tabbed sections for the game detail page.
 * Only real data is shown; Servers carries the honest not-live state.
 */
export function DetailTabs({ description, genre, tags, platforms, offlineSupported, serversNote }: DetailTabsProps) {
  const [tab, setTab] = useState<Tab>('About');

  return (
    <section className="detail-tabs" aria-label="Experience details">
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
        <div className="detail-tab-panel" role="tabpanel" aria-label="About">
          <p className="about-desc">{description}</p>
          <dl className="about-facts">
            <div><dt>Genre</dt><dd>{genre}</dd></div>
            <div><dt>Tags</dt><dd>{tags.length > 0 ? tags.join(', ') : 'None listed'}</dd></div>
            <div><dt>Platforms</dt><dd>{platforms.join(' · ')}</dd></div>
            <div><dt>Offline play</dt><dd>{offlineSupported ? 'Supported' : 'Requires connection'}</dd></div>
          </dl>
        </div>
      )}

      {tab === 'Servers' && (
        <div className="detail-tab-panel" role="tabpanel" aria-label="Servers">
          <p className="servers-note">{serversNote}</p>
          <p className="servers-sub">Server browsing arrives with live multiplayer hosting.</p>
        </div>
      )}

      {tab === 'Store' && (
        <div className="detail-tab-panel" role="tabpanel" aria-label="Store">
          <p className="servers-sub">Per-experience items aren&apos;t set up yet.</p>
          <Link href="/store" className="poko-btn poko-btn-blue">Browse the Store</Link>
        </div>
      )}
    </section>
  );
}
