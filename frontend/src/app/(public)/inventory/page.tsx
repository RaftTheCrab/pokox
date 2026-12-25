'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { StoreItemArtwork } from '@/components/store/StoreItemArtwork';
import { AchievementIcon } from '@/components/ui/BadgeIcon';
import { SkeletonCards } from '@/components/ui/Skeleton';
import { AVATAR_STORE_ITEMS } from '@/lib/data/store';
import type { AchievementBadge } from '@/lib/badges';
import type { InventoryVisibility } from '@/app/api/player/preferences/route';

const INVENTORY_CATEGORIES = [
  { id: 'accessories', label: 'Accessories' },
  { id: 'clothing', label: 'Clothing' },
  { id: 'animations', label: 'Animations' },
  { id: 'body', label: 'Body' },
  { id: 'badges', label: 'Achievements' },
  { id: 'models', label: 'Models' },
  { id: 'audio', label: 'Audio' },
] as const;

type InventoryCategory = (typeof INVENTORY_CATEGORIES)[number]['id'];

const VISIBILITY_LABEL: Record<InventoryVisibility, string> = {
  everyone: 'Everyone',
  friends: 'Friends',
  'no-one': 'Only you',
};

export default function InventoryPage() {
  const [category, setCategory] = useState<InventoryCategory>('accessories');
  const [ownedIds, setOwnedIds] = useState<string[]>([]);
  const [achievements, setAchievements] = useState<AchievementBadge[]>([]);
  const [selectedBadge, setSelectedBadge] = useState<AchievementBadge | null>(null);
  const [visibility, setVisibility] = useState<InventoryVisibility>('everyone');
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    if (!selectedBadge) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setSelectedBadge(null);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [selectedBadge]);

  useEffect(() => {
    const sp = new URLSearchParams(window.location.search);
    const paramCat = sp.get('category');
    if (INVENTORY_CATEGORIES.some((c) => c.id === paramCat)) {
      setCategory(paramCat as InventoryCategory);
    }

    Promise.all([
      fetch('/api/player/inventory', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/preferences', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/badges', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
    ])
      .then(([invData, prefsData, badgeData]) => {
        if (Array.isArray(invData?.ownedIds)) setOwnedIds(invData.ownedIds);
        if (prefsData?.preferences?.inventoryVisibility) {
          setVisibility(prefsData.preferences.inventoryVisibility as InventoryVisibility);
        }
        if (Array.isArray(badgeData?.achievements)) {
          setAchievements(badgeData.achievements as AchievementBadge[]);
        }
      })
      .finally(() => setLoading(false));
  }, []);

  const ownedItems = AVATAR_STORE_ITEMS.filter((item) => ownedIds.includes(item.id));
  const categoryItems =
    category === 'accessories'
      ? ownedItems.filter((item) => item.category === 'Accessories')
      : category === 'clothing'
        ? ownedItems.filter((item) => item.category === 'Clothing')
        : category === 'models'
          ? ownedItems.filter((item) => item.category === 'Models')
          : category === 'audio'
            ? ownedItems.filter((item) => item.category === 'Audio')
            : [];
  const activeLabel = INVENTORY_CATEGORIES.find((c) => c.id === category)?.label ?? 'Accessories';

  return (
    <main className="poko-page-narrow">
      <div
        className="poko-page-header"
        style={{
          paddingBottom: '0.85rem',
          marginBottom: '1.25rem',
          borderBottom: '1px solid var(--poko-border-muted)',
        }}
      >
        <div>
          <h1 className="poko-page-title">My Inventory</h1>
          <div style={{ fontSize: '0.78rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
            Visible to: {VISIBILITY_LABEL[visibility]} ·{' '}
            <Link href="/app/settings" style={{ color: 'var(--poko-text)', fontWeight: 600 }}>
              Change
            </Link>
          </div>
        </div>
        <Link href="/store" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
          Get More
        </Link>
      </div>

      <div style={{ display: 'flex', gap: '1.5rem', alignItems: 'flex-start', flexWrap: 'wrap' }}>
        <nav aria-label="Inventory categories" className="settings-nav">
          {INVENTORY_CATEGORIES.map((c) => {
            const active = category === c.id;
            return (
              <button
                key={c.id}
                type="button"
                onClick={() => setCategory(c.id)}
                aria-current={active ? 'true' : undefined}
                className={active ? 'settings-nav-item active' : 'settings-nav-item'}
              >
                {c.label}
              </button>
            );
          })}
        </nav>

        <div style={{ flex: 1, minWidth: 260, display: 'flex', flexDirection: 'column', gap: '1rem' }}>
          <div style={{ fontSize: '0.84rem', fontWeight: 600, color: 'var(--poko-text-muted)' }}>
            {activeLabel}
          </div>

          {loading ? (
            <SkeletonCards count={4} label="Loading inventory" />
          ) : category === 'badges' ? (
            achievements.length === 0 ? (
              <section className="poko-card" style={{ borderRadius: 8, padding: '2.75rem 1.5rem', textAlign: 'center', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '0.5rem' }}>
                <h2 style={{ margin: 0, fontSize: '1rem', fontWeight: 700 }}>No achievements yet</h2>
                <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                  Achievements earned in experiences appear here.
                </p>
              </section>
            ) : (
              <div className="store-grid">
                {achievements.map((a) => (
                  <button
                    key={a.id}
                    type="button"
                    onClick={() => setSelectedBadge(a)}
                    className="store-item-card"
                    style={{
                      alignItems: 'center',
                      textAlign: 'center',
                      cursor: 'pointer',
                      border: 0,
                      background: 'transparent',
                      color: 'inherit',
                      padding: 0,
                    }}
                  >
                    <div className="store-item-thumb" style={{ borderRadius: '50%', background: 'transparent' }}>
                      <AchievementIcon id={a.id} size={86} earned={a.earned} />
                    </div>
                    <div>
                      <div className="store-item-name">{a.name}</div>
                      <div className="store-item-creator">
                        {a.earned ? (a.kind === 'role' ? 'Official Badge' : 'Earned') : a.threshold ? `${a.threshold} visits` : 'Locked'}
                      </div>
                    </div>
                  </button>
                ))}
              </div>
            )
          ) : categoryItems.length === 0 ? (
            <section className="poko-card" style={{ borderRadius: 8, padding: '2.75rem 1.5rem', textAlign: 'center', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '0.5rem' }}>
              <h2 style={{ margin: 0, fontSize: '1rem', fontWeight: 700 }}>
                {category === 'animations' || category === 'body'
                  ? `Manage ${activeLabel.toLowerCase()} in Avatar Editor`
                  : `No ${activeLabel.toLowerCase()} yet`}
              </h2>
              <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                {category === 'animations' || category === 'body'
                  ? 'Customize your character colors, outfits, and live animations directly.'
                  : 'Items you collect from the Marketplace appear here.'}
              </p>
              <Link
                href={category === 'animations' || category === 'body' ? '/avatar' : '/store'}
                className="poko-btn poko-btn-ghost"
                style={{ marginTop: 4, height: 34 }}
              >
                {category === 'animations' || category === 'body' ? 'Open Avatar Editor' : 'Browse Marketplace'}
              </Link>
            </section>
          ) : (
            <div className="store-grid">
              {categoryItems.map((item) => (
                <Link key={item.id} href="/avatar" className="store-item-card">
                  <div className="store-item-thumb">
                    <StoreItemArtwork itemId={item.id} compact />
                  </div>
                  <div>
                    <div className="store-item-name">{item.name}</div>
                    <div className="store-item-creator">
                      {item.pricePokoins === 0 ? 'Free' : `${item.pricePokoins} Pokoins`}
                    </div>
                  </div>
                </Link>
              ))}
            </div>
          )}
        </div>
      </div>

      {selectedBadge && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label={selectedBadge.name}
          onClick={() => setSelectedBadge(null)}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 1200,
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
            background: 'rgba(0, 0, 0, 0.58)',
            backdropFilter: 'blur(4px)',
          }}
        >
          <div
            className="poko-animate-in"
            onClick={(e) => e.stopPropagation()}
            style={{
              width: '100%',
              maxWidth: 340,
              borderRadius: 12,
              background: 'var(--poko-surface-hover)',
              border: '1px solid var(--poko-border)',
              boxShadow: '0 4px 16px rgba(0, 0, 0, 0.4)',
              padding: '1.35rem',
              textAlign: 'center',
              display: 'flex',
              flexDirection: 'column',
              alignItems: 'center',
              gap: '0.6rem',
            }}
          >
            <AchievementIcon id={selectedBadge.id} size={72} earned={selectedBadge.earned} />
            <h3 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 800 }}>{selectedBadge.name}</h3>
            <span
              style={{
                fontSize: '0.7rem',
                fontWeight: 700,
                padding: '0.16rem 0.55rem',
                borderRadius: 999,
                background: selectedBadge.earned ? 'rgba(0, 176, 111, 0.16)' : 'var(--poko-btn-secondary)',
                color: selectedBadge.earned ? 'var(--poko-green)' : 'var(--poko-text-muted)',
              }}
            >
              {selectedBadge.earned ? 'Earned' : 'Locked'}
            </span>
            <p style={{ margin: 0, fontSize: '0.82rem', color: 'var(--poko-text-muted)', lineHeight: 1.45 }}>
              {selectedBadge.description}
            </p>
            <button type="button" onClick={() => setSelectedBadge(null)} className="poko-btn poko-btn-ghost" style={{ marginTop: 6 }}>
              Close
            </button>
          </div>
        </div>
      )}
    </main>
  );
}
