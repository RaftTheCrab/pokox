'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { PokoAvatarPreview } from '@/components/portal/PokoAvatarPreview';
import { STORE_ITEMS } from '@/lib/data/store';

const TABS = ['Recent', 'Hats', 'Clothing', 'Models', 'Audio'] as const;
const BODY_PARTS = ['All', 'Head', 'Torso', 'Arms', 'Legs'] as const;
type BodyPart = (typeof BODY_PARTS)[number];

const DEFAULT_COLORS = {
  head: '#facc15',
  torso: '#3b82f6',
  arms: '#facc15',
  legs: '#1f2937',
};

const BODY_COLORS = [
  '#f5cba7',
  '#e0ac69',
  '#c68642',
  '#8d5524',
  '#facc15',
  '#ef4444',
  '#3b82f6',
  '#22c55e',
  '#64748b',
  '#1f2937',
];

export default function AvatarEditorPage() {
  const [tab, setTab] = useState<(typeof TABS)[number]>('Recent');
  const [renderMode, setRenderMode] = useState<'2D' | '3D'>('3D');
  const [selectedPart, setSelectedPart] = useState<BodyPart>('Torso');
  const [rotation, setRotation] = useState(0);
  const [colors, setColors] = useState(DEFAULT_COLORS);
  const [ownedIds, setOwnedIds] = useState<string[]>([]);
  const [equippedIds, setEquippedIds] = useState<string[]>([]);
  const [saving, setSaving] = useState(false);
  const [statusMsg, setStatusMsg] = useState<string | null>(null);
  const [username, setUsername] = useState<string | null>(null);

  useEffect(() => {
    Promise.all([
      fetch('/api/player/avatar', { cache: 'no-store' }).then((r) => r.json()),
      fetch('/api/player/inventory', { cache: 'no-store' }).then((r) => r.json()),
    ])
      .then(([avatarData, invData]) => {
        if (avatarData.colors) setColors(avatarData.colors);
        if (avatarData.authenticated && avatarData.user) setUsername(avatarData.user.username);
        if (Array.isArray(invData.ownedIds)) setOwnedIds(invData.ownedIds);
        if (Array.isArray(invData.equippedIds)) setEquippedIds(invData.equippedIds);
      })
      .catch(() => {});
  }, []);

  function applyColor(hex: string) {
    setStatusMsg(null);
    setColors((prev) => {
      if (selectedPart === 'All') {
        return { head: hex, torso: hex, arms: hex, legs: hex };
      }
      const key = selectedPart.toLowerCase() as keyof typeof prev;
      return { ...prev, [key]: hex };
    });
  }

  function handleRandomize() {
    const pick = () => BODY_COLORS[Math.floor(Math.random() * BODY_COLORS.length)];
    setColors({ head: pick(), torso: pick(), arms: pick(), legs: pick() });
    setStatusMsg(null);
  }

  function handleReset() {
    setColors(DEFAULT_COLORS);
    setRotation(0);
    setStatusMsg(null);
  }

  async function handleSave() {
    setSaving(true);
    setStatusMsg(null);
    try {
      const res = await fetch('/api/player/avatar', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify(colors),
      });
      const data = (await res.json()) as { error?: string };
      if (!res.ok) {
        setStatusMsg(data.error ?? 'Could not save avatar.');
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      setStatusMsg('Avatar saved.');
    } catch {
      setStatusMsg('Network error while saving avatar.');
    } finally {
      setSaving(false);
    }
  }

  async function toggleEquip(itemId: string) {
    try {
      const res = await fetch('/api/player/inventory', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ action: 'toggleEquip', itemId }),
      });
      const data = (await res.json()) as { equippedIds?: string[] };
      if (res.ok && Array.isArray(data.equippedIds)) {
        setEquippedIds(data.equippedIds);
      }
    } catch {
      // ignore
    }
  }

  const ownedItems = STORE_ITEMS.filter((item) => {
    if (!ownedIds.includes(item.id)) return false;
    if (tab === 'Recent') return true;
    if (tab === 'Hats') return item.category === 'Accessories';
    return item.category === tab;
  });

  const activeColor =
    selectedPart === 'All'
      ? colors.torso
      : colors[selectedPart.toLowerCase() as keyof typeof colors];

  return (
    <main style={{ maxWidth: 1180, margin: '1.5rem auto', padding: '0 1.25rem' }}>
      <section className='poko-card profile-header'>
        <div className='profile-header-avatar'>
          <PokoAvatarPreview headColor={colors.head} torsoColor={colors.torso} armsColor={colors.arms} legsColor={colors.legs} rotation={rotation} mode='2D' size={84} />
        </div>
        <div className='profile-header-meta'>
          <h1>{username ?? 'Guest'}</h1>
          <p>
            {username
              ? 'This is how other players see you across PokoX.'
              : 'Sign in to save this avatar to your account.'}
          </p>
        </div>
      </section>
      <div style={{ display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '0.75rem', marginBottom: '1rem' }}>
        <h1 style={{ margin: 0, fontSize: '1.35rem', fontWeight: 800 }}>Avatar Editor</h1>
        <div style={{ display: 'flex', gap: '0.5rem' }}>
          <button type="button" onClick={handleRandomize} className="poko-btn poko-btn-ghost" style={{ height: 32, fontSize: '0.75rem' }}>
            Randomize
          </button>
          <button type="button" onClick={handleReset} className="poko-btn poko-btn-ghost" style={{ height: 32, fontSize: '0.75rem' }}>
            Reset
          </button>
          <button
            type="button"
            disabled={saving}
            onClick={handleSave}
            className="poko-btn poko-btn-blue"
            style={{ height: 32, fontSize: '0.75rem' }}
          >
            {saving ? 'Saving…' : 'Save Avatar'}
          </button>
        </div>
      </div>

      {statusMsg && (
        <div
          className="poko-card"
          style={{
            padding: '0.65rem 0.9rem',
            marginBottom: '1rem',
            fontSize: '0.8125rem',
            color: 'var(--poko-text-muted)',
          }}
        >
          {statusMsg}
        </div>
      )}

      <div style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap', marginBottom: '1.25rem' }}>
        {TABS.map((t) => (
          <button
            key={t}
            type="button"
            onClick={() => setTab(t)}
            className={`poko-btn ${tab === t ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
            style={{ padding: '0 0.85rem', height: 32, fontSize: '0.75rem' }}
          >
            {t}
          </button>
        ))}
      </div>

      <div className="poko-two-col">
        <section className="poko-card" style={{ padding: '1rem', minHeight: 360 }}>
          {ownedItems.length === 0 ? (
            <div
              style={{
                minHeight: 320,
                display: 'flex',
                flexDirection: 'column',
                alignItems: 'center',
                justifyContent: 'center',
                gap: '0.75rem',
                color: 'var(--poko-text-muted)',
                fontSize: '0.875rem',
                textAlign: 'center',
              }}
            >
              <span>No owned {tab.toLowerCase()} items yet.</span>
              <Link href="/store" className="poko-btn poko-btn-ghost">
                Browse Store
              </Link>
            </div>
          ) : (
            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(min(100%, 160px), 1fr))', gap: '0.75rem' }}>
              {ownedItems.map((item) => {
                const equipped = equippedIds.includes(item.id);
                return (
                  <button
                    key={item.id}
                    type="button"
                    onClick={() => toggleEquip(item.id)}
                    className="poko-card"
                    style={{
                      padding: '0.75rem',
                      textAlign: 'left',
                      cursor: 'pointer',
                      borderColor: equipped ? 'var(--poko-blue)' : 'var(--poko-border)',
                      color: 'var(--poko-text)',
                    }}
                  >
                    <div
                      style={{
                        height: 76,
                        borderRadius: 6,
                        background: 'var(--poko-surface-elevated)',
                        display: 'flex',
                        alignItems: 'center',
                        justifyContent: 'center',
                        marginBottom: '0.5rem',
                      }}
                    >
                      <div style={{ width: 32, height: 32, borderRadius: 6, background: item.accent }} />
                    </div>
                    <div style={{ fontSize: '0.8125rem', fontWeight: 700 }}>{item.name}</div>
                    <div style={{ fontSize: '0.7rem', color: equipped ? '#60a5fa' : 'var(--poko-text-muted)', marginTop: 2 }}>
                      {equipped ? 'Equipped' : 'Click to equip'}
                    </div>
                  </button>
                );
              })}
            </div>
          )}
        </section>

        <aside style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
          <section className="poko-card" style={{ padding: '1rem' }}>
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', marginBottom: '0.75rem' }}>
              <span style={{ fontSize: '0.75rem', fontWeight: 700, color: 'var(--poko-text-muted)' }}>
                AVATAR RENDER
              </span>
              <div style={{ display: 'flex', gap: 4 }}>
                {(['2D', '3D'] as const).map((m) => (
                  <button
                    key={m}
                    type="button"
                    onClick={() => setRenderMode(m)}
                    className={`poko-btn ${renderMode === m ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
                    style={{ padding: '0 0.55rem', height: 26, fontSize: '0.7rem' }}
                  >
                    {m}
                  </button>
                ))}
              </div>
            </div>

            <div
              style={{
                borderRadius: 'var(--poko-radius-sm)',
                background: 'var(--poko-surface-elevated)',
                border: '1px solid var(--poko-border)',
                padding: '0.5rem',
              }}
            >
              <PokoAvatarPreview
                headColor={colors.head}
                torsoColor={colors.torso}
                armsColor={colors.arms}
                legsColor={colors.legs}
                equippedIds={equippedIds}
                rotation={rotation}
                mode={renderMode}
              />
              {renderMode === '3D' && (
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', padding: '0.25rem 0.5rem 0.4rem' }}>
                  <span style={{ fontSize: '0.6875rem', color: 'var(--poko-text-dim)' }}>Angle</span>
                  <input
                    type="range"
                    min={-45}
                    max={45}
                    value={rotation}
                    onChange={(e) => setRotation(Number(e.target.value))}
                    aria-label="Rotate avatar preview"
                    style={{ flex: 1 }}
                  />
                </div>
              )}
            </div>
          </section>

          <section className="poko-card" style={{ padding: '1rem' }}>
            <div style={{ fontSize: '0.8125rem', fontWeight: 700, marginBottom: '0.6rem' }}>
              Body Colors
            </div>
            <div style={{ display: 'flex', gap: '0.35rem', flexWrap: 'wrap', marginBottom: '0.75rem' }}>
              {BODY_PARTS.map((part) => (
                <button
                  key={part}
                  type="button"
                  onClick={() => setSelectedPart(part)}
                  className={`poko-btn ${selectedPart === part ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
                  style={{ padding: '0 0.55rem', height: 26, fontSize: '0.7rem' }}
                >
                  {part}
                </button>
              ))}
            </div>
            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(5, 1fr)', gap: '0.5rem' }}>
              {BODY_COLORS.map((color) => (
                <button
                  key={color}
                  type="button"
                  onClick={() => applyColor(color)}
                  aria-label={`Select color ${color}`}
                  style={{
                    height: 30,
                    borderRadius: 6,
                    background: color,
                    border: activeColor === color ? '2px solid #ffffff' : '1px solid var(--poko-border)',
                    cursor: 'pointer',
                  }}
                />
              ))}
            </div>
          </section>
        </aside>
      </div>
    </main>
  );
}
