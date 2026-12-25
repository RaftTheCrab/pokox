'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { Icon } from '@/components/ui/Icon';
import { EmptyState } from '@/components/ui/EmptyState';
import { storeEmptyState } from '@/lib/ui/empty-states';

const CATEGORIES = ['All', 'Accessories', 'Clothing', 'Heads', 'Faces', 'Animations', 'Emotes'] as const;
const SORT_OPTIONS = ['Relevance', 'Popular', 'Newest', 'Price: Low to High'] as const;

export default function StorePage() {
  const [category, setCategory] = useState<(typeof CATEGORIES)[number]>('All');
  const [sortBy, setSortBy] = useState<(typeof SORT_OPTIONS)[number]>('Relevance');
  const [query, setQuery] = useState('');

  useEffect(() => {
    const q = new URLSearchParams(window.location.search).get('q');
    if (q) setQuery(q);
  }, []);

  return (
    <main className="poko-page" style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Marketplace</h1>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap', flex: '1 1 320px', justifyContent: 'flex-end' }}>
          <div style={{ position: 'relative', flex: '1 1 220px', maxWidth: 320 }}>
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
              style={{ position: 'absolute', left: 12, top: '50%', transform: 'translateY(-50%)', opacity: 0.55, pointerEvents: 'none' }}
            >
              <circle cx="11" cy="11" r="7" />
              <path d="m20 20-3.5-3.5" />
            </svg>
            <input
              type="search"
              value={query}
              onChange={(e) => setQuery(e.target.value)}
              placeholder="Search Marketplace"
              aria-label="Search Marketplace"
              className="poko-input"
              style={{ width: '100%', paddingLeft: 36 }}
            />
          </div>

          <select
            value={sortBy}
            onChange={(e) => setSortBy(e.target.value as (typeof SORT_OPTIONS)[number])}
            aria-label="Sort items"
            className="poko-select"
            style={{ height: 38 }}
          >
            {SORT_OPTIONS.map((opt) => (
              <option key={opt} value={opt}>
                {opt}
              </option>
            ))}
          </select>

          <Link href="/app/wallet" className="poko-btn poko-btn-blue" style={{ height: 38 }}>
            Pokoins
          </Link>
        </div>
      </div>

      <div className="poko-tabs" role="tablist" aria-label="Marketplace categories" style={{ marginBottom: 0 }}>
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
        {...storeEmptyState(category, query.trim())}
        onCtaClick={() => {
          setCategory('All');
          setQuery('');
        }}
      />
    </main>
  );
}
