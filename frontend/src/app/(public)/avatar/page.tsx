'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';
import { PokoAvatar3D, type PokoAnimation } from '@/components/portal/PokoAvatar3D';
import { PokoPoseThumb } from '@/components/portal/PokoPoseThumb';
import { StoreItemArtwork } from '@/components/store/StoreItemArtwork';
import { CustomColorPickerModal } from '@/components/ui/CustomColorPickerModal';
import { useSession } from '@/components/auth/SessionProvider';
import { AVATAR_STORE_ITEMS } from '@/lib/data/store';

type EditorTab = 'colors' | 'outfits' | 'animation' | 'assets';
type BodyPart = 'All' | 'Head' | 'Torso' | 'Left Arm' | 'Right Arm' | 'Left Leg' | 'Right Leg';

const BODY_PARTS: readonly BodyPart[] = ['All', 'Head', 'Torso', 'Left Arm', 'Right Arm', 'Left Leg', 'Right Leg'];

const OUTFITS_STORAGE_KEY = 'pokox_avatar_outfits_v1';

interface SavedOutfit {
  id: string;
  name: string;
  colors: AvatarColorState;
  animation: PokoAnimation;
}

interface AvatarColorState {
  head: string;
  torso: string;
  arms: string;
  legs: string;
  armL?: string;
  armR?: string;
  legL?: string;
  legR?: string;
}

const POSES: ReadonlyArray<{ id: PokoAnimation; label: string }> = [
  { id: 'Poko_Idle', label: 'Idle' },
  { id: 'Poko_Wave', label: 'Wave' },
  { id: 'Poko_Walk', label: 'Walk' },
  { id: 'Poko_Run', label: 'Run' },
];

const LOCAL_AVATAR_KEY = 'pokox_avatar_colors_v1';

const DEFAULT_COLORS: AvatarColorState = {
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
  const [assetFilter, setAssetFilter] = useState<'All' | 'Accessories' | 'Clothing'>('All');
  const [selectedPart, setSelectedPart] = useState<BodyPart>('Torso');
  const [animation, setAnimation] = useState<PokoAnimation>('Poko_Idle');
  const [yaw, setYaw] = useState(18);
  const [autoRotate, setAutoRotate] = useState(false);
  const [colors, setColors] = useState<AvatarColorState>(DEFAULT_COLORS);
  const [outfits, setOutfits] = useState<SavedOutfit[]>([]);
  const [outfitName, setOutfitName] = useState('');
  const [pickerOpen, setPickerOpen] = useState(false);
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
        const parsed = JSON.parse(saved) as Partial<AvatarColorState>;
        if (parsed.head && parsed.torso && parsed.arms && parsed.legs) {
          setColors({
            head: parsed.head,
            torso: parsed.torso,
            arms: parsed.arms,
            legs: parsed.legs,
            ...(parsed.armL ? { armL: parsed.armL } : {}),
            ...(parsed.armR ? { armR: parsed.armR } : {}),
            ...(parsed.legL ? { legL: parsed.legL } : {}),
            ...(parsed.legR ? { legR: parsed.legR } : {}),
          });
        }
      }
    } catch {
      // ignore
    }

    try {
      const rawOutfits = localStorage.getItem(OUTFITS_STORAGE_KEY);
      if (rawOutfits) {
        const parsed = JSON.parse(rawOutfits) as unknown;
        if (Array.isArray(parsed)) setOutfits(parsed as SavedOutfit[]);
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

  function getPartColor(part: BodyPart): string {
    switch (part) {
      case 'Head':
        return colors.head;
      case 'Torso':
        return colors.torso;
      case 'Left Arm':
        return colors.armL ?? colors.arms;
      case 'Right Arm':
        return colors.armR ?? colors.arms;
      case 'Left Leg':
        return colors.legL ?? colors.legs;
      case 'Right Leg':
        return colors.legR ?? colors.legs;
      default:
        return colors.torso;
    }
  }

  const activeColor = getPartColor(selectedPart);

  useEffect(() => {
    setHexDraft(activeColor.toUpperCase());
  }, [activeColor]);

  useEffect(() => {
    if (!pickerOpen) return;
    const onKey = (e: KeyboardEvent) => {
      if (e.key === 'Escape') setPickerOpen(false);
    };
    window.addEventListener('keydown', onKey);
    return () => window.removeEventListener('keydown', onKey);
  }, [pickerOpen]);

  function updateColors(next: AvatarColorState) {
    setColors(next);
    setStatusMsg(null);
    try {
      localStorage.setItem(LOCAL_AVATAR_KEY, JSON.stringify(next));
    } catch {
      // ignore
    }
  }

  function applyColor(hex: string) {
    switch (selectedPart) {
      case 'All':
        updateColors({
          head: hex,
          torso: hex,
          arms: hex,
          legs: hex,
          armL: hex,
          armR: hex,
          legL: hex,
          legR: hex,
        });
        break;
      case 'Head':
        updateColors({ ...colors, head: hex });
        break;
      case 'Torso':
        updateColors({ ...colors, torso: hex });
        break;
      case 'Left Arm':
        updateColors({ ...colors, armL: hex });
        break;
      case 'Right Arm':
        updateColors({ ...colors, armR: hex });
        break;
      case 'Left Leg':
        updateColors({ ...colors, legL: hex });
        break;
      case 'Right Leg':
        updateColors({ ...colors, legR: hex });
        break;
    }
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

  function handleSaveOutfit(e: React.FormEvent) {
    e.preventDefault();
    const cleaned = outfitName.trim();
    if (!cleaned) return;
    const item: SavedOutfit = {
      id: `out_${Date.now()}`,
      name: cleaned.slice(0, 32),
      colors: { ...colors },
      animation,
    };
    const next = [item, ...outfits].slice(0, 24);
    setOutfits(next);
    setOutfitName('');
    setStatusMsg(`Saved outfit "${item.name}".`);
    try {
      localStorage.setItem(OUTFITS_STORAGE_KEY, JSON.stringify(next));
    } catch {
      // ignore
    }
  }

  function handleLoadOutfit(outfit: SavedOutfit) {
    updateColors({ ...outfit.colors });
    setAnimation(outfit.animation);
    setStatusMsg(`Loaded outfit "${outfit.name}". Click Save to sync.`);
  }

  function handleDeleteOutfit(id: string) {
    const next = outfits.filter((o) => o.id !== id);
    setOutfits(next);
    try {
      localStorage.setItem(OUTFITS_STORAGE_KEY, JSON.stringify(next));
    } catch {
      // ignore
    }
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
        <h1 className="poko-page-title">Avatar Editor</h1>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap' }}>
          <Link href="/store" className="poko-btn poko-btn-ghost" style={{ height: 32 }}>
            Get More
          </Link>
          <button
            type="button"
            onClick={handleReset}
            className="poko-btn poko-btn-ghost"
            style={{ height: 32, color: 'var(--poko-text-muted)' }}
          >
            Reset
          </button>
          <button
            type="button"
            disabled={saving || loading}
            onClick={handleSave}
            className="poko-btn poko-btn-blue"
            style={{ height: 32, padding: '0 0.95rem' }}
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
        <section className="poko-avatar-stage" aria-label="3D Character Preview" style={{ borderRadius: 8 }}>
          <PokoAvatar3D
            headColor={colors.head}
            torsoColor={colors.torso}
            armsColor={colors.arms}
            legsColor={colors.legs}
            armLColor={colors.armL}
            armRColor={colors.armR}
            legLColor={colors.legL}
            legRColor={colors.legR}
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
              ['colors', 'Body'],
              ['outfits', 'Outfits'],
              ['animation', 'Animations'],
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
            <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem', maxWidth: 440 }}>
              {/* Clickable body parts grid */}
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(122px, 1fr))', gap: '0.5rem' }}>
                {BODY_PARTS.map((part) => {
                  const swatch = getPartColor(part);
                  const active = selectedPart === part;
                  return (
                    <button
                      key={part}
                      type="button"
                      onClick={() => setSelectedPart(part)}
                      style={{
                        display: 'flex',
                        alignItems: 'center',
                        gap: '0.55rem',
                        padding: '0.55rem 0.65rem',
                        borderRadius: 8,
                        border: active ? '1.5px solid var(--poko-blue)' : '1px solid var(--poko-border-muted)',
                        background: active ? 'var(--poko-surface-elevated)' : 'var(--poko-surface)',
                        color: 'var(--poko-text)',
                        cursor: 'pointer',
                        textAlign: 'left',
                      }}
                    >
                      <span
                        aria-hidden="true"
                        style={{
                          width: 22,
                          height: 22,
                          borderRadius: '50%',
                          background: swatch,
                          border: '1px solid rgba(255,255,255,0.2)',
                          flexShrink: 0,
                        }}
                      />
                      <span style={{ fontSize: '0.78rem', fontWeight: 600, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                        {part}
                      </span>
                    </button>
                  );
                })}
              </div>

              {/* Quick preset swatches */}
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(6, minmax(0, 1fr))', gap: '0.5rem' }}>
                {BODY_COLORS.map((color) => {
                  const selected = activeColor.toLowerCase() === color.toLowerCase();
                  return (
                    <button
                      key={color}
                      type="button"
                      onClick={() => applyColor(color)}
                      aria-label={`Set ${selectedPart} color to ${color}`}
                      style={{
                        width: '100%',
                        aspectRatio: '1 / 1',
                        maxWidth: 44,
                        borderRadius: '50%',
                        background: color,
                        border: selected ? '2px solid #ffffff' : '1px solid rgba(255,255,255,0.1)',
                        boxShadow: selected ? '0 0 0 2px var(--poko-blue)' : 'none',
                        cursor: 'pointer',
                        justifySelf: 'center',
                      }}
                    />
                  );
                })}
              </div>

              {/* Custom Color Modal trigger (replaces browser-native color input) */}
              <div
                style={{
                  display: 'flex',
                  alignItems: 'center',
                  gap: '0.65rem',
                  paddingTop: '0.85rem',
                  borderTop: '1px solid var(--poko-border-muted)',
                }}
              >
                <button
                  type="button"
                  onClick={() => setPickerOpen(true)}
                  className="poko-btn poko-btn-ghost"
                  style={{ height: 34, gap: '0.5rem' }}
                >
                  <span
                    aria-hidden="true"
                    style={{
                      width: 16,
                      height: 16,
                      borderRadius: 4,
                      background: activeColor,
                      border: '1px solid rgba(255,255,255,0.2)',
                    }}
                  />
                  <span>Custom Color</span>
                </button>
                <input
                  id="avatar-hex-input"
                  name="avatarHexColor"
                  type="text"
                  value={hexDraft}
                  onChange={(e) => handleHexInput(e.target.value)}
                  maxLength={7}
                  aria-label="Hex color value"
                  className="poko-input"
                  style={{ width: 108, height: 34, fontFamily: 'monospace', fontSize: '0.8rem', textTransform: 'uppercase' }}
                />
              </div>
            </div>
          )}

          {tab === 'outfits' && (
            <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
              <form onSubmit={handleSaveOutfit} style={{ display: 'flex', gap: '0.5rem', flexWrap: 'wrap', maxWidth: 420 }}>
                <input
                  type="text"
                  maxLength={32}
                  value={outfitName}
                  onChange={(e) => setOutfitName(e.target.value)}
                  placeholder="Outfit name (e.g. Main)"
                  aria-label="Outfit name"
                  className="poko-input"
                  style={{ flex: '1 1 200px', height: 36 }}
                />
                <button type="submit" disabled={!outfitName.trim()} className="poko-btn poko-btn-blue" style={{ height: 36 }}>
                  Save Current
                </button>
              </form>

              {outfits.length === 0 ? (
                <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '2rem 1.25rem', textAlign: 'center', fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
                  No saved outfits yet. Save your current look above to switch quickly.
                </div>
              ) : (
                <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(150px, 1fr))', gap: '0.75rem' }}>
                  {outfits.map((outfit) => (
                    <div
                      key={outfit.id}
                      style={{
                        borderRadius: 8,
                        background: 'var(--poko-surface)',
                        padding: '0.8rem',
                        display: 'flex',
                        flexDirection: 'column',
                        gap: '0.6rem',
                      }}
                    >
                      {/* Real 3D character render matching saved outfit colors & pose */}
                      <button
                        type="button"
                        onClick={() => handleLoadOutfit(outfit)}
                        aria-label={`Equip ${outfit.name}`}
                        style={{
                          width: '100%',
                          aspectRatio: '1 / 1',
                          borderRadius: 6,
                          border: 0,
                          background: 'var(--poko-surface-elevated)',
                          display: 'flex',
                          alignItems: 'center',
                          justifyContent: 'center',
                          cursor: 'pointer',
                          overflow: 'hidden',
                          padding: 4,
                        }}
                      >
                        <PokoPoseThumb
                          colors={outfit.colors}
                          animation={outfit.animation}
                          alt={outfit.name}
                          animateOnHover
                        />
                      </button>
                      <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', gap: 4 }}>
                        <span style={{ fontSize: '0.8rem', fontWeight: 700, overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                          {outfit.name}
                        </span>
                        <button
                          type="button"
                          onClick={() => handleDeleteOutfit(outfit.id)}
                          aria-label={`Delete ${outfit.name}`}
                          className="poko-icon-btn"
                          style={{ width: 24, height: 24, fontSize: '0.9rem', color: 'var(--poko-danger)' }}
                        >
                          ×
                        </button>
                      </div>
                    </div>
                  ))}
                </div>
              )}
            </div>
          )}

          {tab === 'animation' && (
            <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(140px, 1fr))', gap: '0.75rem', maxWidth: 640 }}>
              {POSES.map((pose) => {
                const active = animation === pose.id;
                return (
                  <button
                    key={pose.id}
                    type="button"
                    onClick={() => handleSelectAnimation(pose.id)}
                    style={{
                      display: 'flex',
                      flexDirection: 'column',
                      gap: '0.5rem',
                      padding: 0,
                      border: 0,
                      background: 'transparent',
                      color: 'var(--poko-text)',
                      textAlign: 'left',
                      cursor: 'pointer',
                    }}
                  >
                    <div
                      style={{
                        position: 'relative',
                        width: '100%',
                        aspectRatio: '1 / 1',
                        borderRadius: 8,
                        background: 'var(--poko-surface-elevated)',
                        outline: active ? '2px solid var(--poko-blue)' : '1px solid var(--poko-border-muted)',
                        outlineOffset: -2,
                        display: 'flex',
                        alignItems: 'center',
                        justifyContent: 'center',
                        overflow: 'hidden',
                        padding: 4,
                      }}
                    >
                      <PokoPoseThumb
                        colors={colors}
                        animation={pose.id}
                        alt={`${pose.label} animation`}
                        animate
                      />

                      {active && (
                        <span
                          style={{
                            position: 'absolute',
                            top: 7,
                            right: 7,
                            padding: '0.14rem 0.45rem',
                            borderRadius: 999,
                            background: 'var(--poko-blue)',
                            color: '#fff',
                            fontSize: '0.66rem',
                            fontWeight: 700,
                          }}
                        >
                          On
                        </span>
                      )}
                    </div>
                    <span style={{ fontSize: '0.84rem', fontWeight: 600, color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)' }}>
                      {pose.label}
                    </span>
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
                <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between', flexWrap: 'wrap', gap: '0.5rem' }}>
                  <div style={{ display: 'inline-flex', gap: 4 }}>
                    {(['All', 'Accessories', 'Clothing'] as const).map((cat) => (
                      <button
                        key={cat}
                        type="button"
                        onClick={() => setAssetFilter(cat)}
                        className={assetFilter === cat ? 'poko-btn poko-btn-blue' : 'poko-btn poko-btn-ghost'}
                        style={{ height: 30, padding: '0 0.7rem', fontSize: '0.78rem' }}
                      >
                        {cat}
                      </button>
                    ))}
                  </div>
                  <Link href="/store" className="poko-btn poko-btn-ghost" style={{ height: 30 }}>
                    Get More
                  </Link>
                </div>
                <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(126px, 1fr))', gap: '0.75rem' }}>
                  {ownedItems
                    .filter((item) => assetFilter === 'All' || item.category === assetFilter)
                    .map((item) => {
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
                            style={equipped ? { outline: '2px solid var(--poko-blue)', outlineOffset: -2 } : undefined}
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

      <CustomColorPickerModal
        open={pickerOpen}
        title={`Custom Color · ${selectedPart}`}
        value={activeColor}
        onChange={applyColor}
        onClose={() => setPickerOpen(false)}
      />
    </main>
  );
}
