'use client';

import Link from 'next/link';
import { useEffect, useMemo, useState } from 'react';
import { STORE_ITEMS, type StoreItem } from '@/lib/data/store';

const CATEGORIES = ['All Items', 'Accessories', 'Clothing', 'Models', 'Audio'] as const;
const SORT_OPTIONS = ['Popular', 'Newest', 'Price: Low to High'] as const;

export default function StorePage() {
  const [category, setCategory] = useState<(typeof CATEGORIES)[number]>('All Items');
  const [sortBy, setSortBy] = useState<(typeof SORT_OPTIONS)[number]>('Popular');
  const [query, setQuery] = useState('');
  const [selected, setSelected] = useState<StoreItem | null>(null);
  const [ownedIds, setOwnedIds] = useState<string[]>([]);
  const [actionMsg, setActionMsg] = useState<string | null>(null);
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    fetch('/api/player/inventory', { cache: 'no-store' })
      .then((res) => res.json() as Promise<{ ownedIds?: string[] }>)
      .then((data) => {
        if (Array.isArray(data.ownedIds)) setOwnedIds(data.ownedIds);
      })
      .catch(() => {});
  }, []);

  async function handleAcquire(item: StoreItem) {
    setBusy(true);
    setActionMsg(null);
    try {
      const res = await fetch('/api/player/inventory', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'acquire', itemId: item.id }),
      });
      const data = (await res.json()) as { error?: string; ownedIds?: string[] };
      if (!res.ok) {
        setActionMsg(data.error ?? 'Could not acquire item.');
        return;
      }
      if (Array.isArray(data.ownedIds)) {
        setOwnedIds(data.ownedIds);
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      setActionMsg(
        item.pricePokoins === 0
          ? `${item.name} added to your inventory.`
          : `Purchased ${item.name} for ${item.pricePokoins} Pokoins.`,
      );
    } catch {
      setActionMsg('Network error. Please try again.');
    } finally {
      setBusy(false);
    }
  }

  const filtered = useMemo(() => {
    const q = query.trim().toLowerCase();
    const list = STORE_ITEMS.filter((item) => {
      if (category !== 'All Items' && item.category !== category) return false;
      if (!q) return true;
      return (
        item.name.toLowerCase().includes(q) ||
        item.category.toLowerCase().includes(q) ||
        item.creator.toLowerCase().includes(q)
      );
    });

    if (sortBy === 'Price: Low to High') {
      return [...list].sort((a, b) => a.pricePokoins - b.pricePokoins);
    }
    if (sortBy === 'Newest') {
      return [...list].reverse();
    }
    return list;
  }, [category, query, sortBy]);

  return (
    <main style={{ maxWidth: 1180, margin: '1.5rem auto', padding: '0 1.25rem' }}>
      <div
        style={{
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'space-between',
          flexWrap: 'wrap',
          gap: '0.75rem',
          marginBottom: '1.25rem',
        }}
      >
        <h1 style={{ margin: 0, fontSize: '1.25rem', fontWeight: 800, letterSpacing: '0.02em' }}>
          MARKETPLACE
        </h1>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap', flex: '1 1 260px', justifyContent: 'flex-end' }}>
          <input
            type="search"
            value={query}
            onChange={(e) => setQuery(e.target.value)}
            placeholder="Search store items & passes..."
            aria-label="Search store items"
            style={{
              flex: '1 1 180px',
              minWidth: 0,
              maxWidth: 260,
              height: 36,
              padding: '0 0.95rem',
              borderRadius: 999,
              border: '1px solid var(--poko-border)',
              background: 'var(--poko-surface-elevated)',
              color: 'var(--poko-text)',
              fontSize: '0.8125rem',
              outline: 'none',
            }}
          />

          <select
            value={sortBy}
            onChange={(e) => setSortBy(e.target.value as (typeof SORT_OPTIONS)[number])}
            aria-label="Sort store items"
            style={{
              height: 36,
              padding: '0 0.75rem',
              borderRadius: 8,
              border: '1px solid var(--poko-border)',
              background: 'var(--poko-surface-elevated)',
              color: 'var(--poko-text)',
              fontSize: '0.8125rem',
              cursor: 'pointer',
            }}
          >
            {SORT_OPTIONS.map((opt) => (
              <option key={opt} value={opt}>
                {opt}
              </option>
            ))}
          </select>
        </div>
      </div>

      <div
        role="tablist"
        aria-label="Store Categories"
        style={{
          display: 'inline-flex',
          gap: '0.35rem',
          flexWrap: 'wrap',
          padding: 4,
          background: 'var(--poko-surface)',
          border: '1px solid var(--poko-border)',
          borderRadius: 10,
          marginBottom: '1.25rem',
        }}
      >
        {CATEGORIES.map((cat) => {
          const active = category === cat;
          return (
            <button
              key={cat}
              type="button"
              role="tab"
              aria-selected={active}
              onClick={() => setCategory(cat)}
              className="poko-btn"
              style={{
                height: 32,
                padding: '0 0.9rem',
                borderRadius: 7,
                fontSize: '0.8125rem',
                background: active ? 'var(--poko-blue)' : 'transparent',
                color: active ? '#ffffff' : 'var(--poko-text-muted)',
                borderColor: 'transparent',
                boxShadow: 'none',
              }}
            >
              {cat}
            </button>
          );
        })}
      </div>

      {filtered.length === 0 ? (
        <section
          className="poko-card"
          style={{ padding: '2.5rem 1.25rem', textAlign: 'center', color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}
        >
          No items in {category}
          {query ? ` matching "${query}"` : ''}.
        </section>
      ) : (
        <div
          style={{
            display: 'grid',
            gridTemplateColumns: 'repeat(auto-fill, minmax(min(100%, 210px), 1fr))',
            gap: '1rem',
          }}
        >
          {filtered.map((item) => {
            const owned = ownedIds.includes(item.id);
            return (
              <button
                key={item.id}
                type="button"
                onClick={() => {
                  setSelected(item);
                  setActionMsg(null);
                }}
                className="poko-card"
                style={{
                  padding: '0.75rem',
                  textAlign: 'left',
                  cursor: 'pointer',
                  display: 'flex',
                  flexDirection: 'column',
                  gap: '0.6rem',
                  color: 'var(--poko-text)',
                }}
              >
                <div
                  style={{
                    height: 120,
                    borderRadius: 7,
                    background: 'var(--poko-surface-elevated)',
                    border: '1px solid var(--poko-border)',
                    display: 'flex',
                    alignItems: 'center',
                    justifyContent: 'center',
                    position: 'relative',
                  }}
                >
                  <div
                    style={{
                      width: 48,
                      height: 48,
                      borderRadius: 8,
                      background: item.accent,
                      border: '2px solid rgba(255,255,255,0.16)',
                    }}
                  />
                  <span
                    style={{
                      position: 'absolute',
                      top: 8,
                      left: 8,
                      padding: '0.15rem 0.45rem',
                      borderRadius: 5,
                      background: 'var(--poko-surface)',
                      border: '1px solid var(--poko-border)',
                      fontSize: '0.6875rem',
                      color: 'var(--poko-text-muted)',
                    }}
                  >
                    {item.category}
                  </span>
                  {owned && (
                    <span
                      style={{
                        position: 'absolute',
                        top: 8,
                        right: 8,
                        padding: '0.15rem 0.45rem',
                        borderRadius: 5,
                        background: 'rgba(22, 163, 74, 0.2)',
                        border: '1px solid rgba(22, 163, 74, 0.45)',
                        fontSize: '0.6875rem',
                        color: '#4ade80',
                        fontWeight: 700,
                      }}
                    >
                      Owned
                    </span>
                  )}
                </div>

                <div>
                  <div style={{ fontWeight: 700, fontSize: '0.9rem' }}>{item.name}</div>
                  <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', marginTop: 4 }}>
                    <span style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>
                      by {item.creator}
                    </span>
                    <span style={{ display: 'inline-flex', alignItems: 'center', gap: 4, fontSize: '0.75rem', fontWeight: 700 }}>
                      {item.pricePokoins === 0 ? (
                        <span style={{ color: '#22c55e' }}>Free</span>
                      ) : (
                        <>
                          <img src="/images/branding/pokoin.png" alt="Pokoins" width={14} height={14} style={{ objectFit: 'contain' }} />
                          <span>{item.pricePokoins}</span>
                        </>
                      )}
                    </span>
                  </div>
                </div>
              </button>
            );
          })}
        </div>
      )}

      {selected && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label={selected.name}
          onClick={() => setSelected(null)}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 60,
            background: 'rgba(0, 0, 0, 0.65)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
          }}
        >
          <div
            className="poko-card"
            onClick={(e) => e.stopPropagation()}
            style={{ width: '100%', maxWidth: 420, padding: '1.35rem', display: 'flex', flexDirection: 'column', gap: '0.9rem' }}
          >
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center' }}>
              <h2 style={{ margin: 0, fontSize: '1.15rem', fontWeight: 800 }}>{selected.name}</h2>
              <button type="button" onClick={() => setSelected(null)} className="poko-btn poko-btn-ghost" style={{ height: 30, padding: '0 0.65rem' }}>
                Close
              </button>
            </div>
            <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.875rem', lineHeight: 1.55 }}>
              {selected.description}
            </p>
            {actionMsg && (
              <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text)', background: 'var(--poko-surface-elevated)', padding: '0.55rem 0.75rem', borderRadius: 6, border: '1px solid var(--poko-border)' }}>
                {actionMsg}
              </div>
            )}
            <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', paddingTop: '0.5rem', borderTop: '1px solid var(--poko-border)', gap: '0.5rem', flexWrap: 'wrap' }}>
              <span style={{ fontWeight: 700, fontSize: '0.875rem' }}>
                {selected.pricePokoins === 0 ? 'Free Starter Item' : `${selected.pricePokoins} Pokoins`}
              </span>
              <div style={{ display: 'flex', gap: '0.5rem' }}>
                {ownedIds.includes(selected.id) && (
                  <Link href="/avatar" className="poko-btn poko-btn-ghost">
                    Open Avatar →
                  </Link>
                )}
                <button
                  type="button"
                  disabled={busy || ownedIds.includes(selected.id)}
                  onClick={() => handleAcquire(selected)}
                  className={`poko-btn ${ownedIds.includes(selected.id) ? 'poko-btn-ghost' : 'poko-btn-blue'}`}
                >
                  {ownedIds.includes(selected.id)
                    ? 'Owned'
                    : busy
                      ? 'Processing…'
                      : selected.pricePokoins === 0
                        ? 'Get Free Item'
                        : `Buy (${selected.pricePokoins})`}
                </button>
              </div>
            </div>
          </div>
        </div>
      )}
    </main>
  );
}
