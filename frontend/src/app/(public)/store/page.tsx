'use client';

import Link from 'next/link';
import { useState } from 'react';

const CATEGORIES = ['All', 'Accessories', 'Clothing', 'Gear', 'Bundles'] as const;
const SORTS = ['Featured', 'Low to High', 'High to Low'] as const;

export default function AvatarMarketplacePage() {
  const [category, setCategory] = useState<(typeof CATEGORIES)[number]>('All');
  const [sort, setSort] = useState<(typeof SORTS)[number]>('Featured');
  const [query, setQuery] = useState('');

  return (
    <main className="poko-page">
      <div className="poko-page-header">
        <h1 className="poko-page-title">Marketplace</h1>
      </div>

      <div className="catalog-toolbar" style={{ marginBottom: 0 }}>
        <div style={{ position: 'relative', flex: '1 1 260px', maxWidth: 400 }}>
          <img
            src="/icons/poko/common/search.png"
            alt=""
            width={16}
            height={16}
            className="poko-icon-img"
            style={{ position: 'absolute', left: 12, top: '50%', transform: 'translateY(-50%)', opacity: 0.6 }}
          />
          <input
            id="marketplace-search"
            name="marketplaceSearch"
            type="search"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Search marketplace"
            aria-label="Search marketplace"
            className="poko-input"
            style={{ width: '100%', paddingLeft: 36 }}
          />
        </div>

        <nav className="sort-links" aria-label="Sort items">
          <span style={{ marginRight: 4 }}>Sort:</span>
          {SORTS.map((s) => (
            <button
              key={s}
              type="button"
              onClick={() => setSort(s)}
              style={{
                background: 'transparent',
                border: 0,
                borderBottom: sort === s ? '1.5px solid var(--poko-text)' : '1.5px solid transparent',
                padding: '0.2rem 0.1rem',
                color: sort === s ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                fontWeight: sort === s ? 600 : 400,
                fontSize: '0.8125rem',
                cursor: 'pointer',
              }}
            >
              {s}
            </button>
          ))}
        </nav>
      </div>

      <div className="filter-chips" role="tablist" aria-label="Avatar Marketplace categories">
        {CATEGORIES.map((cat) => {
          const active = category === cat;
          return (
            <button
              key={cat}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setCategory(cat)}
              className={active ? 'chip active' : 'chip'}
              style={{ cursor: 'pointer' }}
            >
              {cat}
            </button>
          );
        })}
      </div>

      <div className="catalog-subline">
        <p className="catalog-count" aria-live="polite">
          0 items{query.trim() ? ` for "${query.trim()}"` : ''}
        </p>
      </div>

      <section
        className="poko-card"
        aria-label="Marketplace catalog empty"
        style={{
          borderRadius: 14,
          padding: '3rem 1.5rem',
          display: 'flex',
          flexDirection: 'column',
          alignItems: 'center',
          textAlign: 'center',
          gap: '0.6rem',
        }}
      >
        <div
          aria-hidden="true"
          style={{
            width: 44,
            height: 44,
            borderRadius: 12,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            background: 'var(--poko-surface-elevated)',
            color: 'var(--poko-text-muted)',
            marginBottom: 4,
          }}
        >
          <svg width={20} height={20} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.8} strokeLinecap="round" strokeLinejoin="round">
            <path d="M6 2 3 6v14a2 2 0 0 0 2 2h14a2 2 0 0 0 2-2V6l-3-4Z" />
            <path d="M3 6h18" />
            <path d="M16 10a4 4 0 0 1-8 0" />
          </svg>
        </div>
        <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
          {category === 'All' ? 'No items yet' : `No ${category.toLowerCase()} yet`}
        </h2>
        <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
          {query.trim()
            ? `Nothing matched "${query.trim()}".`
            : 'Avatar items published by creators will show up here.'}
        </p>
        <div style={{ display: 'flex', gap: '0.5rem', marginTop: '0.45rem', flexWrap: 'wrap', justifyContent: 'center' }}>
          <Link href="/avatar" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
            Customize Avatar
          </Link>
          <Link href="/app/studio/assets" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
            Creator Store
          </Link>
        </div>
      </section>
    </main>
  );
}
