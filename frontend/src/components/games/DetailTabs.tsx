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

const TAB_BASE =
  'min-h-[38px] cursor-pointer border-b-2 border-transparent bg-transparent px-4 py-2 text-[0.9rem] font-semibold text-text-muted transition-colors hover:text-text';
const TAB_ACTIVE = 'border-accent font-bold text-text';

/**
 * About/Store/Servers tab set for the game-detail page. The info rows ride
 * the .detail-info-list/.detail-info-row primitives in globals.css; the rest
 * is Tailwind utilities over the PR1 tokens.
 */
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
    <section aria-label="Experience details" className="mt-7 flex w-full min-w-0 flex-col gap-4">
      <div className="flex gap-1 border-b border-border" role="tablist">
        {TABS.map((t) => (
          <button
            key={t}
            type="button"
            role="tab"
            aria-selected={tab === t}
            className={`${TAB_BASE} ${tab === t ? TAB_ACTIVE : ''}`}
            onClick={() => setTab(t)}
          >
            {t}
          </button>
        ))}
      </div>

      {tab === 'About' && (
        <div className="flex w-full min-w-0 flex-col gap-6" role="tabpanel" aria-label="About">
          <div className="min-w-0">
            <h2 className="mb-2 text-[1.1rem] font-bold">Description</h2>
            <p className="m-0 text-[0.9rem] leading-[1.55] text-text-muted">{description}</p>
          </div>

          <div className="w-full min-w-0">
            <h2 className="mb-2.5 text-[1.1rem] font-bold">Information</h2>
            <dl className="detail-info-list m-0">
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
        <div className="flex w-full min-w-0 flex-col" role="tabpanel" aria-label="Store">
          <div className="flex w-full flex-wrap items-center justify-between gap-3 rounded-lg border border-border-muted bg-surface p-6">
            <p className="m-0 text-[0.86rem] text-text-muted">No passes yet.</p>
            <Link href="/store" className="poko-btn poko-btn-ghost">
              Browse Marketplace
            </Link>
          </div>
        </div>
      )}

      {tab === 'Servers' && (
        <div className="flex w-full min-w-0 flex-col" role="tabpanel" aria-label="Servers">
          <div className="flex w-full flex-col gap-1 rounded-lg border border-border-muted bg-surface p-6">
            <p className="m-0 text-[0.86rem] text-text">{serversNote}</p>
            <p className="m-0 text-[0.8rem] text-text-muted">No active servers right now.</p>
          </div>
        </div>
      )}
    </section>
  );
}
