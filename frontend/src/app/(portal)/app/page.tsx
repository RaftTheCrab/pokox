'use client';

import Link from 'next/link';
import { useEffect, useRef, useState } from 'react';
import { PokoAvatar3D, type PokoAnimation } from '@/components/portal/PokoAvatar3D';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { FriendsRow } from '@/components/social/FriendsRow';
import { GameArtwork } from '@/components/games/GameArtwork';
import { AchievementIcon, UserBadgeIcon, type UserBadge } from '@/components/ui/BadgeIcon';
import type { AchievementBadge } from '@/lib/badges';
import type { GameEntry } from '@/lib/data/catalog';
import { StoreItemArtwork } from '@/components/store/StoreItemArtwork';
import { AVATAR_STORE_ITEMS } from '@/lib/data/store';
import type { CommunityEntry } from '@/app/api/communities/route';

const LOCAL_AVATAR_KEY = 'pokox_avatar_colors_v1';

const DEFAULT_COLORS = {
  head: '#facc15',
  torso: '#2563eb',
  arms: '#facc15',
  legs: '#1f2937',
};

const POSE_LABELS: Record<PokoAnimation, string> = {
  Poko_Idle: 'Idle',
  Poko_Wave: 'Wave',
  Poko_Walk: 'Walk',
  Poko_Run: 'Run',
};

interface CatalogGame {
  word: string;
  title: string;
  category?: string;
}

export default function ProfilePage() {
  const [username, setUsername] = useState<string | null>(null);
  const [colors, setColors] = useState(DEFAULT_COLORS);
  const [equippedIds, setEquippedIds] = useState<string[]>([]);
  const [friendCount, setFriendCount] = useState(0);
  const [animation, setAnimation] = useState<PokoAnimation>('Poko_Idle');
  const [savedPose, setSavedPose] = useState<PokoAnimation>('Poko_Idle');
  const [bio, setBio] = useState('');
  const [bioDraft, setBioDraft] = useState('');
  const [aboutOpen, setAboutOpen] = useState(false);
  const [moreOpen, setMoreOpen] = useState(false);
  const [savingBio, setSavingBio] = useState(false);
  const [favorites, setFavorites] = useState<CatalogGame[]>([]);
  const [catalogGames, setCatalogGames] = useState<GameEntry[]>([]);
  const [communities, setCommunities] = useState<CommunityEntry[]>([]);
  const [primaryBadges, setPrimaryBadges] = useState<UserBadge[]>([]);
  const [achievements, setAchievements] = useState<AchievementBadge[]>([]);
  const [selectedBadge, setSelectedBadge] = useState<AchievementBadge | null>(null);
  const [tab, setTab] = useState<'about' | 'creations'>('about');
  const [loading, setLoading] = useState(true);
  const moreRef = useRef<HTMLDivElement | null>(null);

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
      fetch('/api/player/profile', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/preferences', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/favorites', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/games', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/communities', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/badges', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
    ])
      .then(([profileData, prefsData, favData, gamesData, commData, badgeData]) => {
        if (profileData?.authenticated && profileData?.username) {
          setUsername(profileData.username);
          if (profileData.colors) setColors(profileData.colors);
        }
        if (Array.isArray(profileData?.equippedIds)) setEquippedIds(profileData.equippedIds);
        if (typeof profileData?.friendCount === 'number') setFriendCount(profileData.friendCount);

        if (prefsData?.preferences?.animation) {
          const anim = prefsData.preferences.animation as PokoAnimation;
          setAnimation(anim);
          setSavedPose(anim);
        }
        if (typeof prefsData?.preferences?.bio === 'string') {
          setBio(prefsData.preferences.bio);
          setBioDraft(prefsData.preferences.bio);
        }

        const favWords: string[] = Array.isArray(favData?.favorites) ? favData.favorites : [];
        const allGames: CatalogGame[] = Array.isArray(gamesData?.games) ? gamesData.games : [];
        setCatalogGames(allGames as GameEntry[]);
        if (favWords.length > 0) {
          const byWord = new Map(allGames.map((g) => [g.word.toLowerCase(), g]));
          setFavorites(
            favWords.map((w) => {
              const found = byWord.get(w.toLowerCase());
              return found ?? { word: w, title: w, category: 'Saved' };
            }),
          );
        }

        const allComm: CommunityEntry[] = Array.isArray(commData?.communities) ? commData.communities : [];
        setCommunities(allComm.filter((c) => c.joined));

        if (Array.isArray(badgeData?.primaryBadges)) {
          setPrimaryBadges(badgeData.primaryBadges as UserBadge[]);
        }
        if (Array.isArray(badgeData?.achievements)) {
          setAchievements(badgeData.achievements as AchievementBadge[]);
        }
      })
      .finally(() => setLoading(false));
  }, []);

  useEffect(() => {
    function handleOutside(e: MouseEvent) {
      if (moreRef.current && !moreRef.current.contains(e.target as Node)) {
        setMoreOpen(false);
      }
    }
    function handleKey(e: KeyboardEvent) {
      if (e.key === 'Escape') {
        setMoreOpen(false);
        setAboutOpen(false);
      }
    }
    document.addEventListener('mousedown', handleOutside);
    document.addEventListener('keydown', handleKey);
    return () => {
      document.removeEventListener('mousedown', handleOutside);
      document.removeEventListener('keydown', handleKey);
    };
  }, []);

  async function handleSaveBio(e: React.FormEvent) {
    e.preventDefault();
    setSavingBio(true);
    try {
      const res = await fetch('/api/player/preferences', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ bio: bioDraft }),
      });
      const data = (await res.json()) as { preferences?: { bio?: string } };
      if (res.ok) {
        const nextBio = data.preferences?.bio ?? bioDraft.trim();
        setBio(nextBio);
        setBioDraft(nextBio);
        setAboutOpen(false);
      }
    } finally {
      setSavingBio(false);
    }
  }

  const displayName = username ?? 'Guest';
  const equippedItems = AVATAR_STORE_ITEMS.filter((item) => equippedIds.includes(item.id));

  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.5rem' }}>
      {/* Hero Banner */}
      <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
        <div
          style={{
            position: 'relative',
            height: 'clamp(220px, 32vh, 300px)',
            width: '100%',
            background: 'radial-gradient(ellipse at 50% 55%, rgba(51, 95, 255, 0.14) 0%, var(--poko-surface) 74%)',
            borderBottom: '1px solid var(--poko-border-muted)',
            overflow: 'hidden',
          }}
        >
          <PokoAvatar3D
            headColor={colors.head}
            torsoColor={colors.torso}
            armsColor={colors.arms}
            legsColor={colors.legs}
            equippedIds={equippedIds}
            animation={animation}
            height={260}
            yaw={16}
          />

          <div style={{ position: 'absolute', top: 12, right: 12, display: 'flex', gap: '0.35rem' }}>
            {(['Poko_Idle', 'Poko_Wave'] as const).map((pose) => (
              <button
                key={pose}
                type="button"
                onClick={() => setAnimation(pose)}
                className={`poko-btn ${animation === pose ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
                style={{ height: 28, padding: '0 0.65rem', fontSize: '0.75rem' }}
              >
                {pose === 'Poko_Idle' ? 'Idle' : 'Wave'}
              </button>
            ))}
          </div>
        </div>

        <div style={{ padding: '0.85rem 1.5rem 1.35rem', position: 'relative' }}>
          <div
            style={{
              display: 'flex',
              alignItems: 'center',
              justifyContent: 'space-between',
              flexWrap: 'wrap',
              gap: '1rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'flex-start', gap: '1rem', flexWrap: 'wrap' }}>
              <div
                style={{
                  position: 'relative',
                  width: 84,
                  height: 84,
                  marginTop: '-46px',
                  borderRadius: '50%',
                  flexShrink: 0,
                  background: 'var(--poko-surface)',
                  boxShadow: '0 6px 20px rgba(0,0,0,0.5), 0 0 0 1px var(--poko-border)',
                }}
              >
                <PokoHeadshot
                  headColor={colors.head}
                  torsoColor={colors.torso}
                  armsColor={colors.arms}
                  legsColor={colors.legs}
                  size={84}
                  border="4px solid var(--poko-surface)"
                />
                {username && (
                  <span
                    aria-label="Online"
                    style={{
                      position: 'absolute',
                      right: 3,
                      bottom: 3,
                      width: 16,
                      height: 16,
                      borderRadius: '50%',
                      background: 'var(--poko-green)',
                      border: '3px solid var(--poko-surface)',
                    }}
                  />
                )}
              </div>

              <div style={{ paddingBottom: '0.15rem' }}>
                {loading ? (
                  <div style={{ display: 'flex', flexDirection: 'column', gap: 7, paddingTop: 4 }}>
                    <div className="skeleton" style={{ width: 120, height: 22, borderRadius: 6 }} />
                    <div className="skeleton" style={{ width: 84, height: 12, borderRadius: 6 }} />
                  </div>
                ) : (
                  <>
                    <h1
                      style={{
                        margin: 0,
                        fontSize: '1.45rem',
                        fontWeight: 800,
                        fontFamily: 'var(--font-display), var(--font-body), sans-serif',
                        lineHeight: 1.15,
                        display: 'inline-flex',
                        alignItems: 'center',
                        gap: '0.4rem',
                        flexWrap: 'wrap',
                      }}
                    >
                      <span>{displayName}</span>
                      {primaryBadges.map((b) => (
                        <UserBadgeIcon key={b} badge={b} size={18} />
                      ))}
                    </h1>
                    <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                      {username ? `@${username}` : 'Not signed in'}
                    </div>
                  </>
                )}
              </div>
            </div>

            <div style={{ display: 'flex', alignItems: 'center', gap: '0.45rem', paddingBottom: '0.15rem' }}>
              {username ? (
                <button
                  type="button"
                  onClick={() => setAboutOpen(true)}
                  className="poko-btn poko-btn-ghost"
                  style={{ height: 34 }}
                >
                  Edit Profile
                </button>
              ) : (
                <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
                  Sign In
                </Link>
              )}
              <Link href="/avatar" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                Edit Avatar
              </Link>
              <div ref={moreRef} style={{ position: 'relative' }}>
                <button
                  type="button"
                  aria-label="More options"
                  onClick={() => setMoreOpen((v) => !v)}
                  className="poko-btn poko-btn-ghost"
                  style={{ width: 34, height: 34, padding: 0 }}
                >
                  •••
                </button>
                {moreOpen && (
                  <div className="poko-account-menu" role="menu" style={{ minWidth: 150 }}>
                    <Link href="/inventory" role="menuitem" onClick={() => setMoreOpen(false)}>
                      Inventory
                    </Link>
                    <a href="#favorites" role="menuitem" onClick={() => setMoreOpen(false)}>
                      Favorites
                    </a>
                  </div>
                )}
              </div>
            </div>
          </div>

          <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexWrap: 'wrap', marginTop: '0.9rem' }}>
            {friendCount > 0 && (
              <Link
                href="/social"
                style={{
                  display: 'inline-flex',
                  alignItems: 'center',
                  height: 26,
                  padding: '0 0.7rem',
                  borderRadius: 999,
                  background: 'var(--poko-surface-elevated)',
                  color: 'var(--poko-text)',
                  fontSize: '0.78rem',
                  fontWeight: 600,
                  textDecoration: 'none',
                }}
              >
                {friendCount} {friendCount === 1 ? 'Friend' : 'Friends'}
              </Link>
            )}
          </div>

          <div style={{ marginTop: '0.65rem', fontSize: '0.84rem', color: 'var(--poko-text-muted)', display: 'flex', flexDirection: 'column', alignItems: 'flex-start', gap: 2 }}>
            {bio && <span style={{ color: 'var(--poko-text)' }}>{bio}</span>}
            {username ? (
              <button
                type="button"
                onClick={() => setAboutOpen(true)}
                style={{
                  background: 'transparent',
                  border: 0,
                  padding: 0,
                  color: 'var(--poko-text-dim)',
                  fontSize: '0.78rem',
                  fontWeight: 600,
                  cursor: 'pointer',
                }}
              >
                {bio ? 'more' : 'Add bio'}
              </button>
            ) : (
              <span style={{ fontSize: '0.78rem', color: 'var(--poko-text-dim)' }}>
                Sign in to customize your profile and save progress.
              </span>
            )}
          </div>
        </div>
      </section>

      {/* Profile Tabs */}
      <div className="poko-tabs" role="tablist" aria-label="Profile sections" style={{ marginBottom: 0 }}>
        <button
          type="button"
          role="tab"
          aria-selected={tab === 'about'}
          onClick={() => setTab('about')}
          className={`poko-tab ${tab === 'about' ? 'active' : ''}`}
        >
          About
        </button>
        <button
          type="button"
          role="tab"
          aria-selected={tab === 'creations'}
          onClick={() => setTab('creations')}
          className={`poko-tab ${tab === 'creations' ? 'active' : ''}`}
        >
          Creations
        </button>
      </div>

      {tab === 'about' ? (
        <div style={{ display: 'flex', flexDirection: 'column', gap: '1.75rem' }}>
          {/* 1. Currently Wearing */}
          <section aria-label="Currently Wearing">
            <div className="poko-section-head">
              <h2>Currently Wearing</h2>
              <Link href="/avatar" className="poko-section-link">
                Edit Avatar
              </Link>
            </div>
            {equippedItems.length === 0 ? (
              <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1.5rem 1.25rem', display: 'flex', alignItems: 'center', justifyContent: 'space-between', flexWrap: 'wrap', gap: '0.75rem' }}>
                <span style={{ fontSize: '0.875rem', color: 'var(--poko-text-muted)' }}>
                  No accessories equipped ({POSE_LABELS[savedPose]} pose).
                </span>
                <Link href="/avatar" className="poko-btn poko-btn-blue">
                  Customize Avatar
                </Link>
              </div>
            ) : (
              <div className="store-grid">
                {equippedItems.map((item) => (
                  <Link key={item.id} href="/inventory" className="store-item-card">
                    <div className="store-item-thumb">
                      <StoreItemArtwork itemId={item.id} compact />
                    </div>
                    <div>
                      <div className="store-item-name">{item.name}</div>
                      <div className="store-item-creator">{item.category}</div>
                    </div>
                  </Link>
                ))}
              </div>
            )}
          </section>

          {/* 2. Favorites */}
          <section id="favorites" aria-label="Favorites">
            <div className="poko-section-head">
              <h2>Favorites</h2>
              <Link href="/games" className="poko-section-link">
                Discover
              </Link>
            </div>
            {favorites.length === 0 ? (
              <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1.5rem 1.25rem', textAlign: 'center', fontSize: '0.875rem', color: 'var(--poko-text-muted)' }}>
                No favorite games yet.
              </div>
            ) : (
              <div className="poko-game-grid">
                {favorites.map((game) => (
                  <Link
                    key={game.word}
                    href={`/games/${encodeURIComponent(game.word)}`}
                    className="game-tile"
                  >
                    <div className="game-tile-thumb">
                      <GameArtwork word={game.word} />
                    </div>
                    <div className="game-tile-title">{game.title}</div>
                    <div className="game-tile-meta">
                      <span>{game.category ?? 'Experience'}</span>
                    </div>
                  </Link>
                ))}
              </div>
            )}
          </section>

          {/* 3. Friends */}
          <FriendsRow games={catalogGames} />

          {/* 4. Communities */}
          <section aria-label="Communities">
            <div className="poko-section-head">
              <h2>Communities</h2>
              <Link href="/communities" className="poko-section-link">
                See all
              </Link>
            </div>
            {communities.length === 0 ? (
              <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1.5rem 1.25rem', textAlign: 'center', fontSize: '0.875rem', color: 'var(--poko-text-muted)' }}>
                Not in any communities yet.
              </div>
            ) : (
              <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(160px, 1fr))', gap: '0.75rem' }}>
                {communities.map((c) => (
                  <Link
                    key={c.id}
                    href={`/communities/${encodeURIComponent(c.id)}`}
                    style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '0.9rem', textDecoration: 'none', display: 'flex', flexDirection: 'column', gap: '0.45rem' }}
                  >
                    <div
                      style={{
                        width: 48,
                        height: 48,
                        borderRadius: 8,
                        background: 'var(--poko-btn-secondary)',
                        display: 'flex',
                        alignItems: 'center',
                        justifyContent: 'center',
                        fontWeight: 800,
                        fontSize: '0.95rem',
                        color: 'var(--poko-text)',
                      }}
                    >
                      {c.name.slice(0, 2).toUpperCase()}
                    </div>
                    <div style={{ fontSize: '0.86rem', fontWeight: 700, color: 'var(--poko-text)', overflow: 'hidden', textOverflow: 'ellipsis', whiteSpace: 'nowrap' }}>
                      {c.name}
                    </div>
                    <div style={{ fontSize: '0.73rem', color: 'var(--poko-text-muted)' }}>
                      {c.members} {c.members === 1 ? 'member' : 'members'}
                    </div>
                  </Link>
                ))}
              </div>
            )}
          </section>

          {/* 5. Achievements */}
          <section aria-label="Achievements">
            <div className="poko-section-head">
              <h2>Achievements</h2>
              <Link href="/inventory?category=badges" className="poko-section-link">
                See all
              </Link>
            </div>
            {achievements.length === 0 ? (
              <div style={{ borderRadius: 8, background: 'var(--poko-surface)', padding: '1.5rem 1.25rem', textAlign: 'center', fontSize: '0.875rem', color: 'var(--poko-text-muted)' }}>
                No achievements yet.
              </div>
            ) : (
              <div className="store-grid">
                {achievements.map((badge) => (
                  <button
                    key={badge.id}
                    type="button"
                    onClick={() => setSelectedBadge(badge)}
                    className="store-item-card"
                    style={{ opacity: badge.earned ? 1 : 0.45, alignItems: 'center', textAlign: 'center' }}
                  >
                    <div
                      className="store-item-thumb"
                      style={{ borderRadius: '50%', background: 'transparent' }}
                    >
                      <AchievementIcon id={badge.id} size={86} earned={badge.earned} />
                    </div>
                    <div>
                      <div className="store-item-name">{badge.name}</div>
                      <div className="store-item-creator">
                        {badge.earned ? (badge.kind === 'role' ? 'Official Badge' : 'Earned') : badge.threshold ? `${badge.threshold} visits` : 'Locked'}
                      </div>
                    </div>
                  </button>
                ))}
              </div>
            )}
          </section>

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
                background: 'rgba(0, 0, 0, 0.55)',
                backdropFilter: 'blur(4px)',
                display: 'flex',
                alignItems: 'center',
                justifyContent: 'center',
                padding: '1rem',
              }}
            >
              <div
                className="poko-animate-in"
                onClick={(e) => e.stopPropagation()}
                style={{
                  width: '100%',
                  maxWidth: 380,
                  borderRadius: 12,
                  background: 'var(--poko-surface-hover)',
                  border: '1px solid var(--poko-border)',
                  boxShadow: '0 4px 16px rgba(0, 0, 0, 0.4)',
                  padding: '1.5rem',
                  display: 'flex',
                  flexDirection: 'column',
                  alignItems: 'center',
                  textAlign: 'center',
                  gap: '0.75rem',
                }}
              >
                <AchievementIcon id={selectedBadge.id} size={88} earned={selectedBadge.earned} />
                <h3 style={{ margin: 0, fontSize: '1.15rem', fontWeight: 700 }}>{selectedBadge.name}</h3>
                <span style={{ fontSize: '0.75rem', fontWeight: 600, color: selectedBadge.earned ? 'var(--poko-green)' : 'var(--poko-text-dim)' }}>
                  {selectedBadge.earned ? (selectedBadge.kind === 'role' ? 'Official Badge · Earned' : 'Achievement · Earned') : 'Locked'}
                </span>
                <p style={{ margin: 0, fontSize: '0.875rem', color: 'var(--poko-text-muted)', lineHeight: 1.5 }}>
                  {selectedBadge.description}
                </p>
                <button type="button" onClick={() => setSelectedBadge(null)} className="poko-btn poko-btn-ghost" style={{ width: '100%', marginTop: 4 }}>
                  Close
                </button>
              </div>
            </div>
          )}
        </div>
      ) : (
        <section className="poko-card" style={{ borderRadius: 8, padding: '2.5rem 1.5rem', textAlign: 'center', display: 'flex', flexDirection: 'column', alignItems: 'center', gap: '0.5rem' }}>
          <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>No creations yet</h2>
          <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            Games published from Poko Studio will show up here.
          </p>
          <Link href="/app/studio" className="poko-btn poko-btn-ghost" style={{ marginTop: 6, height: 34 }}>
            Creator Hub
          </Link>
        </section>
      )}

      {/* About / Edit Bio Modal */}
      {aboutOpen && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label={`About ${displayName}`}
          onClick={() => setAboutOpen(false)}
          style={{
            position: 'fixed',
            inset: 0,
            zIndex: 120,
            background: 'rgba(0, 0, 0, 0.62)',
            backdropFilter: 'blur(3px)',
            display: 'flex',
            alignItems: 'center',
            justifyContent: 'center',
            padding: '1rem',
          }}
        >
          <div
            onClick={(e) => e.stopPropagation()}
            className="poko-animate-in"
            style={{
              width: '100%',
              maxWidth: 420,
              background: 'var(--poko-surface)',
              border: '1px solid var(--poko-border)',
              borderRadius: 12,
              padding: '1.25rem',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.9rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
              <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 700 }}>
                About {username ? `@${username}` : displayName}
              </h2>
              <button
                type="button"
                aria-label="Close"
                onClick={() => setAboutOpen(false)}
                style={{
                  width: 30,
                  height: 30,
                  borderRadius: '50%',
                  border: 0,
                  background: 'transparent',
                  color: 'var(--poko-text-muted)',
                  fontSize: '1.2rem',
                  cursor: 'pointer',
                }}
              >
                ×
              </button>
            </div>

            <form onSubmit={handleSaveBio} style={{ display: 'flex', flexDirection: 'column', gap: '0.65rem' }}>
              <textarea
                rows={4}
                maxLength={200}
                value={bioDraft}
                onChange={(e) => setBioDraft(e.target.value)}
                placeholder="Write a short bio"
                aria-label="Bio"
                className="poko-input"
                style={{ padding: '0.65rem 0.75rem', fontSize: '0.84rem', resize: 'vertical' }}
              />
              <div style={{ display: 'flex', justifyContent: 'flex-end', gap: '0.5rem' }}>
                <button type="button" onClick={() => setAboutOpen(false)} className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                  Cancel
                </button>
                <button type="submit" disabled={savingBio} className="poko-btn poko-btn-blue" style={{ height: 34 }}>
                  {savingBio ? 'Saving...' : 'Save'}
                </button>
              </div>
            </form>
          </div>
        </div>
      )}
    </main>
  );
}
