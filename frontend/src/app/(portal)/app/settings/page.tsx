'use client';

import Link from 'next/link';
import { useRouter } from 'next/navigation';
import { useEffect, useRef, useState } from 'react';
import {
  ACCENT_PRESETS,
  applyAccentPreset,
  applyThemeMode,
  hydrateAppearance,
  type ThemeMode,
} from '@/lib/theme/appearance';
import { WriteBatchQueue } from '@/lib/client/write-batch';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { SkeletonRows } from '@/components/ui/Skeleton';

const CATEGORIES = [
  'Account Info',
  'Security',
  'Privacy',
  'Notifications',
  'Appearance',
  'Connected Accounts',
] as const;
type Category = (typeof CATEGORIES)[number];

const NOTIF_STORAGE_KEY = 'pokox_notif_prefs_v1';

interface NotifPrefs {
  friendRequests: boolean;
  directMessages: boolean;
  communityUpdates: boolean;
  experienceUpdates: boolean;
}

const DEFAULT_NOTIF_PREFS: NotifPrefs = {
  friendRequests: true,
  directMessages: true,
  communityUpdates: true,
  experienceUpdates: false,
};

function StatusPill({ label, tone = 'neutral' }: { label: string; tone?: 'green' | 'neutral' }) {
  return (
    <span
      style={{
        display: 'inline-flex',
        alignItems: 'center',
        height: 22,
        padding: '0 0.55rem',
        borderRadius: 999,
        fontSize: '0.72rem',
        fontWeight: 600,
        whiteSpace: 'nowrap',
        background: tone === 'green' ? 'rgba(0, 176, 111, 0.16)' : 'var(--poko-btn-secondary)',
        color: tone === 'green' ? 'var(--poko-green)' : 'var(--poko-text-muted)',
      }}
    >
      {label}
    </span>
  );
}

export default function SettingsPage() {
  const router = useRouter();
  const [category, setCategory] = useState<Category>('Account Info');
  const [theme, setTheme] = useState<ThemeMode>('dark');
  const [accent, setAccent] = useState<string>('cobalt');
  const [inventoryVisibility, setInventoryVisibility] = useState<'everyone' | 'friends' | 'no-one'>('everyone');
  const [messagePrivacy, setMessagePrivacy] = useState<'everyone' | 'friends' | 'no-one'>('friends');
  const [notifPrefs, setNotifPrefs] = useState<NotifPrefs>(DEFAULT_NOTIF_PREFS);
  const [username, setUsername] = useState<string | null>(null);
  const [colors, setColors] = useState<{
    head: string;
    torso: string;
    arms: string;
    legs: string;
    armL?: string;
    armR?: string;
    legL?: string;
    legR?: string;
  }>({
    head: '#facc15',
    torso: '#2563eb',
    arms: '#facc15',
    legs: '#1f2937',
  });
  const [balance, setBalance] = useState(0);
  const [favoriteCount, setFavoriteCount] = useState(0);
  const [loading, setLoading] = useState(true);
  const [signingOut, setSigningOut] = useState(false);
  const prefQueueRef = useRef<WriteBatchQueue<Record<string, unknown>> | null>(null);

  useEffect(() => {
    const queue = new WriteBatchQueue<Record<string, unknown>>({
      maxBatchSize: 5,
      flushDelayMs: 1200,
      send: (items) => {
        const merged = Object.assign({}, ...items);
        return fetch('/api/player/preferences', {
          method: 'POST',
          headers: { 'Content-Type': 'application/json' },
          body: JSON.stringify(merged),
        })
          .then(() => undefined)
          .catch(() => undefined);
      },
      sendBeacon: (items) => {
        if (typeof navigator === 'undefined' || !navigator.sendBeacon) return;
        const merged = Object.assign({}, ...items);
        const blob = new Blob([JSON.stringify(merged)], { type: 'application/json' });
        navigator.sendBeacon('/api/player/preferences', blob);
      },
    });
    prefQueueRef.current = queue;
    const onHide = () => queue.flushBeacon();
    window.addEventListener('pagehide', onHide);
    return () => {
      window.removeEventListener('pagehide', onHide);
      queue.flush();
      prefQueueRef.current = null;
    };
  }, []);

  useEffect(() => {
    const hydrated = hydrateAppearance();
    setTheme(hydrated.theme);
    setAccent(hydrated.accentId);

    try {
      const rawNotif = localStorage.getItem(NOTIF_STORAGE_KEY);
      if (rawNotif) {
        setNotifPrefs({ ...DEFAULT_NOTIF_PREFS, ...(JSON.parse(rawNotif) as Partial<NotifPrefs>) });
      }
    } catch {
      // ignore
    }

    Promise.all([
      fetch('/api/player/preferences', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
      fetch('/api/player/profile', { cache: 'no-store' }).then((r) => r.json()).catch(() => ({})),
    ])
      .then(([prefsData, profileData]) => {
        if (prefsData?.preferences?.theme) {
          setTheme(prefsData.preferences.theme as ThemeMode);
          applyThemeMode(prefsData.preferences.theme as ThemeMode);
        }
        if (prefsData?.preferences?.accent && applyAccentPreset(prefsData.preferences.accent)) {
          setAccent(prefsData.preferences.accent);
        }
        if (prefsData?.preferences?.inventoryVisibility) {
          setInventoryVisibility(prefsData.preferences.inventoryVisibility);
        }
        if (prefsData?.preferences?.messagePrivacy) {
          setMessagePrivacy(prefsData.preferences.messagePrivacy);
        }
        if (prefsData?.preferences?.notifications && typeof prefsData.preferences.notifications === 'object') {
          setNotifPrefs({ ...DEFAULT_NOTIF_PREFS, ...prefsData.preferences.notifications });
        }
        if (profileData?.authenticated && profileData?.username) {
          setUsername(profileData.username);
          if (profileData.colors) setColors(profileData.colors);
          if (typeof profileData.balance === 'number') setBalance(profileData.balance);
        }
        if (typeof profileData?.favoriteCount === 'number') {
          setFavoriteCount(profileData.favoriteCount);
        }
      })
      .finally(() => setLoading(false));
  }, []);

  function updateAccent(id: string) {
    if (applyAccentPreset(id)) {
      setAccent(id);
      prefQueueRef.current?.enqueue({ accent: id });
    }
  }

  function updateTheme(next: ThemeMode) {
    setTheme(next);
    applyThemeMode(next);
    prefQueueRef.current?.enqueue({ theme: next });
  }

  function updateInventoryVisibility(next: 'everyone' | 'friends' | 'no-one') {
    setInventoryVisibility(next);
    prefQueueRef.current?.enqueue({ inventoryVisibility: next });
  }

  function toggleNotif(key: keyof NotifPrefs) {
    setNotifPrefs((prev) => {
      const next = { ...prev, [key]: !prev[key] };
      try {
        localStorage.setItem(NOTIF_STORAGE_KEY, JSON.stringify(next));
      } catch {
        // ignore
      }
      prefQueueRef.current?.enqueue({ notifications: next });
      return next;
    });
  }

  function updateMessagePrivacy(next: 'everyone' | 'friends' | 'no-one') {
    setMessagePrivacy(next);
    prefQueueRef.current?.enqueue({ messagePrivacy: next });
  }

  async function handleSignOut() {
    setSigningOut(true);
    try {
      await fetch('/api/auth/logout', { method: 'POST' });
      window.dispatchEvent(new Event('pokox-state-changed'));
      router.push('/login');
      router.refresh();
    } finally {
      setSigningOut(false);
    }
  }

  return (
    <main className="poko-page-narrow" style={{ paddingBottom: '5.5rem', minWidth: 0 }}>
      <div
        className="poko-page-header"
        style={{
          paddingBottom: '0.85rem',
          marginBottom: '1.25rem',
          borderBottom: '1px solid var(--poko-border-muted)',
        }}
      >
        <h1 className="poko-page-title">Settings</h1>
      </div>

      <div style={{ display: 'flex', gap: '1.5rem', alignItems: 'flex-start', flexWrap: 'wrap' }}>
        <nav aria-label="Settings categories" className="settings-nav">
          {CATEGORIES.map((c) => {
            const active = category === c;
            return (
              <button
                key={c}
                type="button"
                onClick={() => setCategory(c)}
                aria-current={active ? 'true' : undefined}
                className={active ? 'settings-nav-item active' : 'settings-nav-item'}
              >
                {c}
              </button>
            );
          })}
        </nav>

        <div style={{ flex: 1, minWidth: 260, display: 'flex', flexDirection: 'column', gap: '0.85rem' }}>
          {category === 'Account Info' && (
            loading ? (
              <SkeletonRows rows={4} withAvatar label="Loading account settings" />
            ) : (
            <>
              <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
                <div className="settings-row" style={{ background: 'var(--poko-surface-elevated)' }}>
                  <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
                    <PokoHeadshot
                      headColor={colors.head}
                      torsoColor={colors.torso}
                      armsColor={colors.arms}
                      legsColor={colors.legs}
                      armLColor={colors.armL}
                      armRColor={colors.armR}
                      legLColor={colors.legL}
                      legRColor={colors.legR}
                      size={44}
                    />
                    <div>
                      <div className="settings-row-label" style={{ fontSize: '0.95rem' }}>{username ?? 'Guest'}</div>
                      <div className="settings-row-value">
                        {username ? `@${username}` : 'Sign in to sync settings across devices'}
                      </div>
                    </div>
                  </div>
                  {username ? (
                    <div style={{ display: 'flex', gap: '0.45rem', flexWrap: 'wrap' }}>
                      <Link href={`/users/${encodeURIComponent(username)}`} className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                        View Profile
                      </Link>
                      <Link href="/avatar" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
                        Edit Avatar
                      </Link>
                    </div>
                  ) : (
                    <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 34 }}>
                      Sign In
                    </Link>
                  )}
                </div>

                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Pokoins</div>
                    <div className="settings-row-value" style={{ fontVariantNumeric: 'tabular-nums' }}>
                      {username ? `${balance} available` : 'Sign in to view balance'}
                    </div>
                  </div>
                  <Link href="/app/wallet" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                    Wallet
                  </Link>
                </div>

                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Saved Favorites</div>
                    <div className="settings-row-value" style={{ fontVariantNumeric: 'tabular-nums' }}>
                      {favoriteCount} {favoriteCount === 1 ? 'experience' : 'experiences'}
                    </div>
                  </div>
                  <Link href="/games" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                    Discover
                  </Link>
                </div>

                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Support</div>
                    <div className="settings-row-value">Submit or track support tickets</div>
                  </div>
                  <Link href="/app/tickets" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                    Tickets
                  </Link>
                </div>
              </section>

              {username && (
                <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
                  <div className="settings-row">
                    <div>
                      <div className="settings-row-label">Session</div>
                      <div className="settings-row-value">Signed in on this browser</div>
                    </div>
                    <button
                      type="button"
                      disabled={signingOut}
                      onClick={handleSignOut}
                      className="poko-btn poko-btn-outline"
                      style={{ height: 34 }}
                    >
                      {signingOut ? 'Signing out…' : 'Sign Out'}
                    </button>
                  </div>
                </section>
              )}
            </>
            )
          )}

          {category === 'Security' && (
            <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
              <div className="settings-row">
                <div>
                  <div className="settings-row-label">Session Cookie</div>
                  <div className="settings-row-value">HttpOnly · SameSite=Lax</div>
                </div>
                <StatusPill label={username ? 'Active' : 'Signed out'} tone={username ? 'green' : 'neutral'} />
              </div>

              <div className="settings-row">
                <div>
                  <div className="settings-row-label">Origin Protection</div>
                  <div className="settings-row-value">Blocks cross-site requests</div>
                </div>
                <StatusPill label="Enabled" tone="green" />
              </div>

              <div className="settings-row">
                <div>
                  <div className="settings-row-label">Password</div>
                  <div className="settings-row-value">Reset your password by email</div>
                </div>
                <Link href="/login" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
                  Reset
                </Link>
              </div>

              <div className="settings-row">
                <div>
                  <div className="settings-row-label">Developer Access Keys</div>
                  <div className="settings-row-value">Manage publishing keys</div>
                </div>
                <Link href="/app/studio/keys" className="poko-btn poko-btn-ghost">
                  Manage
                </Link>
              </div>
            </section>
          )}

          {category === 'Privacy' && (
            <>
              <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Inventory visibility</div>
                    <div className="settings-row-value">Choose who can view items in your inventory</div>
                  </div>
                  {!username && <StatusPill label="Saved locally" />}
                </div>
                <div role="radiogroup" aria-label="Inventory visibility">
                  {([
                    ['everyone', 'Everyone', 'Visible to all PokoX users'],
                    ['friends', 'Friends', 'Only players on your friends list'],
                    ['no-one', 'No one', 'Private to your account'],
                  ] as const).map(([value, label, desc]) => {
                    const selected = inventoryVisibility === value;
                    return (
                      <button
                        key={value}
                        type="button"
                        role="radio"
                        aria-checked={selected}
                        onClick={() => updateInventoryVisibility(value)}
                        className="settings-row"
                        style={{
                          width: '100%',
                          borderLeft: 0,
                          borderRight: 0,
                          borderTop: 0,
                          background: selected ? 'var(--poko-surface-elevated)' : 'transparent',
                          color: 'var(--poko-text)',
                          textAlign: 'left',
                          cursor: 'pointer',
                        }}
                      >
                        <div>
                          <div style={{ fontSize: '0.85rem', fontWeight: selected ? 700 : 600 }}>{label}</div>
                          <div className="settings-row-value">{desc}</div>
                        </div>
                        <span
                          aria-hidden="true"
                          style={{
                            width: 18,
                            height: 18,
                            borderRadius: '50%',
                            border: selected ? '5px solid var(--poko-blue)' : '1.5px solid var(--poko-text-dim)',
                            boxSizing: 'border-box',
                            flexShrink: 0,
                          }}
                        />
                      </button>
                    );
                  })}
                </div>
              </section>

              <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Who can message me</div>
                    <div className="settings-row-value">Control who can start direct chats with you</div>
                  </div>
                  <select
                    aria-label="Who can message me"
                    className="poko-select"
                    value={messagePrivacy}
                    onChange={(e) => updateMessagePrivacy(e.target.value as 'everyone' | 'friends' | 'no-one')}
                    style={{ height: 34, fontSize: '0.8rem' }}
                  >
                    <option value="everyone">Everyone</option>
                    <option value="friends">Friends</option>
                    <option value="no-one">No one</option>
                  </select>
                </div>
                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Cookies</div>
                    <div className="settings-row-value">Session and preferences only</div>
                  </div>
                  <StatusPill label="Minimal" tone="green" />
                </div>
              </section>
            </>
          )}

          {category === 'Notifications' && (
            <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
              {([
                ['friendRequests', 'Friend Requests', 'Notify when someone sends or accepts a friend request'],
                ['directMessages', 'Direct Messages', 'Notify when you receive a new chat message'],
                ['communityUpdates', 'Community Updates', 'Shouts, invites, and role changes from your communities'],
                ['experienceUpdates', 'Experience Releases', 'Notify when favorited experiences publish updates'],
              ] as const).map(([key, label, desc]) => (
                <div key={key} className="settings-row">
                  <div>
                    <div className="settings-row-label">{label}</div>
                    <div className="settings-row-value">{desc}</div>
                  </div>
                  <button
                    type="button"
                    role="switch"
                    aria-checked={notifPrefs[key]}
                    aria-label={label}
                    className="poko-switch"
                    onClick={() => toggleNotif(key)}
                  />
                </div>
              ))}
            </section>
          )}

          {category === 'Appearance' && (
            <>
              <section className="poko-card" style={{ overflow: 'hidden' }}>
                <div className="settings-row">
                  <div>
                    <div className="settings-row-label">Dark Mode</div>
                    <div className="settings-row-value">Switch between dark and light theme</div>
                  </div>
                  <button
                    type="button"
                    role="switch"
                    aria-checked={theme === 'dark'}
                    aria-label="Dark Mode"
                    className="poko-switch"
                    onClick={() => updateTheme(theme === 'dark' ? 'light' : 'dark')}
                  />
                </div>
              </section>

              <section className="poko-card" style={{ padding: '1rem 1.25rem' }}>
                <div className="settings-row-label" style={{ marginBottom: 4 }}>Accent</div>
                <div className="settings-row-value" style={{ marginBottom: '0.75rem' }}>
                  Primary button and active indicator color
                </div>
                <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fit, minmax(140px, 1fr))', gap: '0.55rem' }}>
                  {ACCENT_PRESETS.map((swatch) => {
                    const active = accent === swatch.id;
                    return (
                      <button
                        key={swatch.id}
                        type="button"
                        onClick={() => updateAccent(swatch.id)}
                        style={{
                          display: 'flex',
                          alignItems: 'center',
                          gap: '0.6rem',
                          padding: '0.6rem 0.8rem',
                          borderRadius: 'var(--poko-radius-md)',
                          border: active ? `1.5px solid ${swatch.color}` : '1px solid var(--poko-border)',
                          background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                          color: 'var(--poko-text)',
                          fontSize: '0.8125rem',
                          fontWeight: 600,
                          cursor: 'pointer',
                          textAlign: 'left',
                        }}
                      >
                        <span
                          aria-hidden="true"
                          style={{
                            width: 18,
                            height: 18,
                            borderRadius: '50%',
                            background: swatch.color,
                            flexShrink: 0,
                          }}
                        />
                        <span>{swatch.label}</span>
                      </button>
                    );
                  })}
                </div>
              </section>
            </>
          )}

          {category === 'Connected Accounts' && (
            <section className="poko-card" style={{ overflow: 'hidden', borderRadius: 8 }}>
              <div className="settings-row">
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
                  <span
                    aria-hidden="true"
                    style={{
                      width: 36,
                      height: 36,
                      borderRadius: 10,
                      background: 'var(--poko-surface-elevated)',
                      display: 'inline-flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                      flexShrink: 0,
                    }}
                  >
                    <svg width={16} height={16} viewBox="0 0 24 24" aria-hidden="true">
                      <path fill="#4285F4" d="M22.56 12.25c0-.78-.07-1.53-.2-2.25H12v4.26h5.92c-.26 1.37-1.04 2.53-2.21 3.31v2.77h3.57c2.08-1.92 3.28-4.74 3.28-8.09z" />
                      <path fill="#34A853" d="M12 23c2.97 0 5.46-.98 7.28-2.66l-3.57-2.77c-.98.66-2.23 1.06-3.71 1.06-2.86 0-5.29-1.93-6.16-4.53H2.18v2.84C3.99 20.53 7.7 23 12 23z" />
                      <path fill="#FBBC05" d="M5.84 14.09c-.22-.66-.35-1.36-.35-2.09s.13-1.43.35-2.09V7.07H2.18C1.43 8.55 1 10.22 1 12s.43 3.45 1.18 4.93l3.66-2.84z" />
                      <path fill="#EA4335" d="M12 5.38c1.62 0 3.06.56 4.21 1.64l3.15-3.15C17.45 2.09 14.97 1 12 1 7.7 1 3.99 3.47 2.18 7.07l3.66 2.84c.87-2.6 3.3-4.53 6.16-4.53z" />
                    </svg>
                  </span>
                  <div>
                    <div className="settings-row-label">Google</div>
                    <div className="settings-row-value">Available on sign-in</div>
                  </div>
                </div>
                <StatusPill label="Supported" tone="green" />
              </div>

              <div className="settings-row">
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem' }}>
                  <span
                    aria-hidden="true"
                    style={{
                      width: 36,
                      height: 36,
                      borderRadius: 10,
                      background: 'var(--poko-surface-elevated)',
                      color: 'var(--poko-text-muted)',
                      display: 'inline-flex',
                      alignItems: 'center',
                      justifyContent: 'center',
                      flexShrink: 0,
                    }}
                  >
                    <svg width={16} height={16} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.85} strokeLinecap="round" strokeLinejoin="round">
                      <rect x="2" y="4" width="20" height="16" rx="2" />
                      <path d="m22 7-8.97 5.7a1.94 1.94 0 0 1-2.06 0L2 7" />
                    </svg>
                  </span>
                  <div>
                    <div className="settings-row-label">Email &amp; Password</div>
                    <div className="settings-row-value">Email verification enabled</div>
                  </div>
                </div>
                <StatusPill label="Supported" tone="green" />
              </div>
            </section>
          )}
        </div>
      </div>
    </main>
  );
}
