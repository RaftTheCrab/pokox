'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { Icon } from '@/components/ui/Icon';
import { EmptyState } from '@/components/ui/EmptyState';

const CATEGORIES = ['All', 'Models', 'Audio', 'Prefabs', 'Materials'] as const;

export default function CreatorStorePage() {
  const [category, setCategory] = useState<(typeof CATEGORIES)[number]>('All');
  const [query, setQuery] = useState('');

  useEffect(() => {
    const q = new URLSearchParams(window.location.search).get('q');
    if (q) setQuery(q);
  }, []);

  return (
    <main className="poko-page" style={{ display: 'flex', flexDirection: 'column', gap: '1rem', paddingBottom: '5.5rem', minWidth: 0 }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Creator Store</h1>
        <Link href="/store" className="poko-btn poko-btn-ghost">
          Marketplace
        </Link>
      </div>

      <div style={{ position: 'relative', maxWidth: 400 }}>
        <svg
          width={15}
          height={15}
          viewBox="0 0 24 24"
          fill="none"
          stroke="currentColor"
          strokeWidth={2}
          strokeLinecap="round"
          strokeLinejoin="round"
          aria-hidden="true"
          style={{ position: 'absolute', left: 12, top: '50%', transform: 'translateY(-50%)', opacity: 0.55 }}
        >
          <circle cx="11" cy="11" r="7" />
          <path d="m20 20-3.5-3.5" />
        </svg>
        <input
          type="search"
          value={query}
          onChange={(e) => setQuery(e.target.value)}
          placeholder="Search Creator Store"
          aria-label="Search Creator Store"
          className="poko-input"
          style={{ width: '100%', paddingLeft: 36 }}
        />
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Creator asset categories" style={{ marginBottom: 0 }}>
        {CATEGORIES.map((cat) => {
          const active = category === cat;
          return (
            <button
              key={cat}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setCategory(cat)}
              className={active ? 'poko-tab active' : 'poko-tab'}
            >
              {cat}
            </button>
          );
        })}
      </div>

      <EmptyState
        icon={<Icon name="store" width={28} height={28} />}
        heading={category === 'All' ? 'No assets yet.' : `No ${category.toLowerCase()} yet.`}
        copy={query.trim() ? `No results for “${query.trim()}”.` : 'Published Studio assets will appear here.'}
        cta={{ href: '/app/studio', label: 'Creator Hub' }}
      />
    </main>
  );
}
