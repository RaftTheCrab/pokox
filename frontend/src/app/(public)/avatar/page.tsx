'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { PokoAvatar3D, type PokoAnimation } from '@/components/portal/PokoAvatar3D';
import { StoreItemArtwork } from '@/components/store/StoreItemArtwork';
import { useSession } from '@/components/auth/SessionProvider';
import { AVATAR_STORE_ITEMS } from '@/lib/data/store';

type EditorTab = 'colors' | 'animation' | 'assets';
type BodyPart = 'All' | 'Head' | 'Torso' | 'Arms' | 'Legs';

const BODY_PARTS: readonly BodyPart[] = ['All', 'Head', 'Torso', 'Arms', 'Legs'];

const POSES: ReadonlyArray<{ id: PokoAnimation; label: string }> = [
  { id: 'Poko_Idle', label: 'Idle' },
  { id: 'Poko_Wave', label: 'Wave' },
  { id: 'Poko_Walk', label: 'Walk' },
  { id: 'Poko_Run', label: 'Run' },
];

const LOCAL_AVATAR_KEY = 'pokox_avatar_colors_v1';

const DEFAULT_COLORS = {
  head: '#facc15',
  torso: '#335fff',
  arms: '#facc15',
  legs: '#1f2937',
};

const BODY_COLORS = [
  '#fde6d2', '#f5cba7', '#e0ac69', '#c68642', '#8d5524', '#5c3a21',
  '#facc15', '#fb923c', '#ef4444', '#f43f5e', '#ec4899', '#a855f7',
  '#6366f1', '#335fff', '#0ea5e9', '#14b8a6', '#22c55e', '#84cc16',
  '#f8fafc', '#cbd5e1', '#64748b', '#334155', '#1f2937', '#0f172a',
];

export default function AvatarEditorPage() {
  const [tab, setTab] = useState<EditorTab>('colors');
  const [selectedPart, setSelectedPart] = useState<BodyPart>('Torso');
  const [animation, setAnimation] = useState<PokoAnimation>('Poko_Idle');
  const [yaw, setYaw] = useState(18);
  const [autoRotate, setAutoRotate] = useState(false);
  const [colors, setColors] = useState(DEFAULT_COLORS);
  const [hexDraft, setHexDraft] = useState('#335FFF');
  const [ownedIds, setOwnedIds] = useState<string[]>([]);
  const [equippedIds, setEquippedIds] = useState<string[]>([]);
  const [saving, setSaving] = useState(false);
  const [loading, setLoading] = useState(true);
  const [statusMsg, setStatusMsg] = useState<string | null>(null);
  const { authenticated, username } = useSession();

  useEffect(() => {
    try {
      const saved = localStorage.getItem(LOCAL_AVATAR_KEY);
      if (saved) {
        const parsed = JSON.parse(saved) as Partial<typeof DEFAULT_COLORS>;
        if (parsed.head && parsed.torso && parsed.arms && parsed.legs) {
          setColors({
            head: parsed.head,
            torso: parsed.torso,
            arms: parsed.arms,
            legs: parsed.legs,
          });
        }
      }
    } catch {
      // ignore
    }

    Promise.all([
      fetch('/api/player/avatar', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/inventory', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/preferences', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
    ])
      .then(([avatarData, invData, prefsData]) => {
        if (authenticated && avatarData?.colors) {
          setColors(avatarData.colors);
        }
        if (Array.isArray(invData?.ownedIds)) setOwnedIds(invData.ownedIds);
        if (Array.isArray(invData?.equippedIds)) setEquippedIds(invData.equippedIds);
        if (prefsData?.preferences?.animation) {
          setAnimation(prefsData.preferences.animation as PokoAnimation);
        }
      })
      .finally(() => setLoading(false));
  }, [authenticated]);

  const activeColor =
    selectedPart === 'All'
      ? colors.torso
      : colors[selectedPart.toLowerCase() as keyof typeof colors];

  useEffect(() => {
    setHexDraft(activeColor.toUpperCase());
  }, [activeColor]);

  function updateColors(next: typeof DEFAULT_COLORS) {
    setColors(next);
    setStatusMsg(null);
    try {
      localStorage.setItem(LOCAL_AVATAR_KEY, JSON.stringify(next));
    } catch {
      // ignore
    }
  }

  function applyColor(hex: string) {
    if (selectedPart === 'All') {
      updateColors({ head: hex, torso: hex, arms: hex, legs: hex });
      return;
    }
    const key = selectedPart.toLowerCase() as keyof typeof colors;
    updateColors({ ...colors, [key]: hex });
  }

  function handleHexInput(value: string) {
    setHexDraft(value);
    const cleaned = value.trim().startsWith('#') ? value.trim() : `#${value.trim()}`;
    if (/^#[0-9a-fA-F]{6}$/.test(cleaned)) {
      applyColor(cleaned.toLowerCase());
    }
  }

  function handleSelectAnimation(next: PokoAnimation) {
    setAnimation(next);
    fetch('/api/player/preferences', {
      method: 'POST',
      headers: { 'Content-Type': 'application/json' },
      body: JSON.stringify({ animation: next }),
    }).catch(() => {});
  }

  function handleReset() {
    updateColors(DEFAULT_COLORS);
    handleSelectAnimation('Poko_Idle');
    setYaw(18);
    setAutoRotate(false);
  }

  async function handleSave() {
    if (!username) {
      setStatusMsg('Saved in this browser. Sign in to sync.');
      return;
    }
    setSaving(true);
    setStatusMsg(null);
    try {
      const [avatarRes] = await Promise.all([
        fetch('/api/player/avatar', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(colors),
        }),
        fetch('/api/player/preferences', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify({ animation }),
        }),
      ]);
      const data = (await avatarRes.json()) as { error?: string };
      if (!avatarRes.ok) {
        setStatusMsg(data.error ?? 'Could not save avatar.');
        return;
      }
      window.dispatchEvent(new Event('pokox-state-changed'));
      setStatusMsg('Saved.');
    } catch {
      setStatusMsg('Network error.');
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

  const ownedItems = AVATAR_STORE_ITEMS.filter((item) => ownedIds.includes(item.id));

  return (
    <main className="poko-page">
      <div className="poko-page-header" style={{ marginBottom: '0.9rem' }}>
        <h1 className="poko-page-title">Avatar</h1>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.6rem' }}>
          <button
            type="button"
            onClick={handleReset}
            style={{
              height: 30,
              padding: '0 0.5rem',
              border: 'none',
              background: 'transparent',
              color: 'var(--poko-text-muted)',
              fontSize: '0.8rem',
              fontWeight: 600,
              cursor: 'pointer',
            }}
          >
            Reset
          </button>
          <button
            type="button"
            disabled={saving || loading}
            onClick={handleSave}
            className="poko-btn poko-btn-blue"
            style={{ height: 30, padding: '0 0.9rem' }}
          >
            {saving ? 'Saving…' : 'Save'}
          </button>
        </div>
      </div>

      {statusMsg && (
        <div
          role="status"
          style={{
            marginBottom: '0.85rem',
            fontSize: '0.8rem',
            color: 'var(--poko-text-muted)',
          }}
        >
          {statusMsg}
        </div>
      )}

      <div className="poko-avatar-editor-grid">
        {/* Left: Clean 3D Character Viewport */}
        <section className="poko-avatar-stage" aria-label="3D Character Preview" style={{ borderRadius: 14 }}>
          <PokoAvatar3D
            headColor={colors.head}
            torsoColor={colors.torso}
            armsColor={colors.arms}
            legsColor={colors.legs}
            equippedIds={equippedIds}
            animation={animation}
            yaw={yaw}
            onYawChange={(deg) => {
              setAutoRotate(false);
              setYaw(deg);
            }}
            autoRotate={autoRotate}
            height={440}
          />

          <div
            style={{
              position: 'absolute',
              bottom: 12,
              left: 14,
              fontSize: '0.72rem',
              color: 'rgba(247, 247, 248, 0.55)',
              pointerEvents: 'none',
            }}
          >
            Drag to rotate
          </div>

          <div style={{ position: 'absolute', top: 12, right: 12, display: 'flex', gap: '0.35rem' }}>
            <button
              type="button"
              onClick={() => setAutoRotate((v) => !v)}
              aria-pressed={autoRotate}
              style={{
                height: 28,
                padding: '0 0.65rem',
                border: 'none',
                borderRadius: 6,
                background: autoRotate ? 'var(--poko-blue)' : 'rgba(18, 18, 21, 0.55)',
                backdropFilter: 'blur(6px)',
                color: '#f7f7f8',
                fontSize: '0.75rem',
                fontWeight: 600,
                cursor: 'pointer',
              }}
            >
              {autoRotate ? 'Stop' : 'Spin'}
            </button>
            <button
              type="button"
              onClick={() => {
                setYaw(18);
                setAutoRotate(false);
              }}
              style={{
                height: 28,
                padding: '0 0.65rem',
                border: 'none',
                borderRadius: 6,
                background: 'rgba(18, 18, 21, 0.55)',
                backdropFilter: 'blur(6px)',
                color: '#f7f7f8',
                fontSize: '0.75rem',
                fontWeight: 600,
                cursor: 'pointer',
              }}
            >
              Center
            </button>
          </div>
        </section>

        {/* Right: Clean Tabbed Controls */}
        <section style={{ minWidth: 0, display: 'flex', flexDirection: 'column', gap: '1.15rem' }}>
          <div className="poko-tabs" role="tablist" aria-label="Avatar sections" style={{ marginBottom: 0 }}>
            {([
              ['colors', 'Body Colors'],
              ['animation', 'Animation'],
              ['assets', 'Assets'],
            ] as const).map(([id, label]) => (
              <button
                key={id}
                type="button"
                role="tab"
                aria-selected={tab === id}
                onClick={() => setTab(id)}
                className={`poko-tab ${tab === id ? 'active' : ''}`}
              >
                {label}
              </button>
            ))}
          </div>

          {tab === 'colors' && (
            <div style={{ display: 'flex', flexDirection: 'column', gap: '1.15rem', maxWidth: 420 }}>
              <div
                role="tablist"
                aria-label="Body part"
                style={{
                  display: 'inline-flex',
                  alignSelf: 'flex-start',
                  gap: 2,
                  padding: 3,
                  borderRadius: 10,
                  background: 'var(--poko-surface)',
                  border: '1px solid var(--poko-border-muted)',
                }}
              >
                {BODY_PARTS.map((part) => {
                  const active = selectedPart === part;
                  return (
                    <button
                      key={part}
                      type="button"
                      role="tab"
                      aria-selected={active}
                      onClick={() => setSelectedPart(part)}
                      style={{
                        height: 30,
                        padding: '0 0.75rem',
                        border: 0,
                        borderRadius: 7,
                        background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                        color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                        fontSize: '0.78rem',
                        fontWeight: active ? 650 : 500,
                        cursor: 'pointer',
                        transition: 'background-color 120ms ease, color 120ms ease',
                      }}
                    >
                      {part}
                    </button>
                  );
                })}
              </div>

              <div
                style={{
                  display: 'grid',
                  gridTemplateColumns: 'repeat(6, minmax(0, 1fr))',
                  gap: '0.6rem',
                }}
              >
                {BODY_COLORS.map((color) => {
                  const selected = activeColor.toLowerCase() === color.toLowerCase();
                  return (
                    <button
                      key={color}
                      type="button"
                      onClick={() => applyColor(color)}
                      aria-label={`Set ${selectedPart} color to ${color}`}
                      style={{
                        width: 42,
                        height: 42,
                        borderRadius: '50%',
                        background: color,
                        border: selected ? '2px solid #ffffff' : '1px solid rgba(255,255,255,0.1)',
                        boxShadow: selected ? '0 0 0 2px var(--poko-blue)' : 'none',
                        cursor: 'pointer',
                      }}
                    />
                  );
                })}
              </div>

              {/* Clean inline hex color picker (replaces clunky preset/custom chip buttons) */}
              <div
                style={{
                  display: 'flex',
                  alignItems: 'center',
                  gap: '0.6rem',
                  paddingTop: '0.9rem',
                  borderTop: '1px solid var(--poko-border-muted)',
                }}
              >
                <label
                  aria-label="Color picker"
                  style={{
                    width: 30,
                    height: 30,
                    borderRadius: '50%',
                    overflow: 'hidden',
                    border: '1px solid var(--poko-border)',
                    cursor: 'pointer',
                    flexShrink: 0,
                    position: 'relative',
                    background: activeColor,
                  }}
                >
                  <input
                    id="avatar-color-picker"
                    name="avatarColorPicker"
                    type="color"
                    value={activeColor}
                    onChange={(e) => applyColor(e.target.value)}
                    style={{
                      opacity: 0,
                      position: 'absolute',
                      inset: 0,
                      width: '100%',
                      height: '100%',
                      cursor: 'pointer',
                    }}
                  />
                </label>
                <input
                  id="avatar-hex-input"
                  name="avatarHexColor"
                  type="text"
                  value={hexDraft}
                  onChange={(e) => handleHexInput(e.target.value)}
                  maxLength={7}
                  aria-label="Hex color value"
                  className="poko-input"
                  style={{
                    width: 110,
                    height: 32,
                    fontFamily: 'monospace',
                    fontSize: '0.8rem',
                    textTransform: 'uppercase',
                  }}
                />
                <span style={{ fontSize: '0.78rem', color: 'var(--poko-text-muted)' }}>
                  {selectedPart}
                </span>
              </div>
            </div>
          )}

          {tab === 'animation' && (
            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(2, minmax(0, 180px))', gap: '0.6rem' }}>
              {POSES.map((pose) => {
                const active = animation === pose.id;
                return (
                  <button
                    key={pose.id}
                    type="button"
                    onClick={() => handleSelectAnimation(pose.id)}
                    style={{
                      height: 44,
                      padding: '0 1rem',
                      borderRadius: 'var(--poko-radius-md)',
                      border: active ? '1.5px solid var(--poko-blue)' : '1px solid var(--poko-border-muted)',
                      background: active ? 'var(--poko-surface-elevated)' : 'var(--poko-surface)',
                      color: 'var(--poko-text)',
                      fontSize: '0.875rem',
                      fontWeight: 600,
                      textAlign: 'left',
                      cursor: 'pointer',
                    }}
                  >
                    {pose.label}
                  </button>
                );
              })}
            </div>
          )}

          {tab === 'assets' && (
            ownedItems.length === 0 ? (
              <section className="poko-empty-state" style={{ padding: '2rem 1.25rem' }}>
                <h2>No items owned</h2>
                <Link href="/store" className="poko-btn poko-btn-blue" style={{ marginTop: 4 }}>
                  Get More
                </Link>
              </section>
            ) : (
              <div style={{ display: 'flex', flexDirection: 'column', gap: '0.85rem' }}>
                <div style={{ display: 'flex', justifyContent: 'flex-end' }}>
                  <Link href="/store" className="poko-btn poko-btn-ghost" style={{ height: 30 }}>
                    Get More
                  </Link>
                </div>
                <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(120px, 1fr))', gap: '0.75rem' }}>
                  {ownedItems.map((item) => {
                    const equipped = equippedIds.includes(item.id);
                    return (
                      <button
                        key={item.id}
                        type="button"
                        onClick={() => toggleEquip(item.id)}
                        className="store-item-card"
                      >
                        <div
                          className="store-item-thumb"
                          style={{ borderColor: equipped ? 'var(--poko-blue)' : undefined }}
                        >
                          <StoreItemArtwork itemId={item.id} compact />
                          {equipped && <span className="store-item-badge">On</span>}
                        </div>
                        <div className="store-item-name">{item.name}</div>
                      </button>
                    );
                  })}
                </div>
              </div>
            )
          )}
        </section>
      </div>
    </main>
  );
}
