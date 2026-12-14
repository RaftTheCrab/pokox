'use client';

import Link from 'next/link';
import { usePathname, useRouter } from 'next/navigation';
import { useCallback, useEffect, useState } from 'react';

function NavIcon({ name }: { name: 'games' | 'store' | 'avatar' | 'create' | 'social' }) {
  const common = {
    width: 15,
    height: 15,
    viewBox: '0 0 24 24',
    fill: 'none',
    stroke: 'currentColor',
    strokeWidth: 2,
    strokeLinecap: 'round' as const,
    strokeLinejoin: 'round' as const,
    style: { display: 'block', flexShrink: 0 },
  };

  switch (name) {
    case 'games':
      return (
        <svg {...common}>
          <path d="M3 10.5 12 3l9 7.5V20a1 1 0 0 1-1 1h-5v-6H9v6H4a1 1 0 0 1-1-1z" />
        </svg>
      );
    case 'store':
      return (
        <svg {...common}>
          <path d="M6 7h12l1 13H5L6 7z" />
          <path d="M9 7a3 3 0 0 1 6 0" />
        </svg>
      );
    case 'avatar':
      return (
        <svg {...common}>
          <circle cx="12" cy="8" r="4" />
          <path d="M5 20a7 7 0 0 1 14 0" />
        </svg>
      );
    case 'create':
      return (
        <svg {...common}>
          <path d="m16 18 6-6-6-6" />
          <path d="m8 6-6 6 6 6" />
        </svg>
      );
    case 'social':
      return (
        <svg {...common}>
          <circle cx="9" cy="8" r="3" />
          <circle cx="17" cy="9" r="2.5" />
          <path d="M3 20a6 6 0 0 1 12 0" />
          <path d="M15 20a4.5 4.5 0 0 1 6 0" />
        </svg>
      );
  }
}

const NAV_ITEMS = [
  { href: '/home', label: 'HOME', icon: 'games' as const },
  { href: '/store', label: 'STORE', icon: 'store' as const },
  { href: '/avatar', label: 'AVATAR', icon: 'avatar' as const },
  { href: '/app/studio', label: 'CREATE', icon: 'create' as const },
  { href: '/social', label: 'SOCIAL', icon: 'social' as const },
];

function MiniCharacterAvatar({ headColor, torsoColor }: { headColor: string; torsoColor: string }) {
  return (
    <svg viewBox="0 0 32 32" width={24} height={24} aria-hidden="true" style={{ borderRadius: '50%', background: '#1e293b', flexShrink: 0, display: 'block' }}>
      <rect x="10" y="5" width="12" height="11" rx="2.5" fill={headColor} />
      <circle cx="14" cy="10" r="1.1" fill="#111827" />
      <circle cx="18" cy="10" r="1.1" fill="#111827" />
      <path d="M13.5 13 Q16 14.8 18.5 13" fill="none" stroke="#111827" strokeWidth="1.2" strokeLinecap="round" />
      <rect x="8" y="17" width="16" height="12" rx="2" fill={torsoColor} />
    </svg>
  );
}

export function Navbar() {
  const pathname = usePathname();
  const [username, setUsername] = useState<string | null>(null);
  const [balance, setBalance] = useState<number>(0);
  const [avatarColors, setAvatarColors] = useState({ head: '#facc15', torso: '#2563eb' });
  const router = useRouter();
  const [accountMenuOpen, setAccountMenuOpen] = useState(false);
  const [notificationsOpen, setNotificationsOpen] = useState(false);

  const refreshState = useCallback(() => {
    fetch('/api/auth/session', { cache: 'no-store' })
      .then(
        (r) =>
          r.json() as Promise<{
            authenticated: boolean;
            user: { username: string } | null;
            balance?: number;
            avatarColors?: { head: string; torso: string };
          }>,
      )
      .then((data) => {
        setUsername(data.authenticated && data.user ? data.user.username : null);
        if (typeof data.balance === 'number') {
          setBalance(data.balance);
        }
        if (data.avatarColors) {
          setAvatarColors({
            head: data.avatarColors.head,
            torso: data.avatarColors.torso,
          });
        }
      })
      .catch(() => {});
  }, []);

  useEffect(() => {
    try {
      const savedTheme = localStorage.getItem('pokox_theme');
      if (savedTheme === 'light' || savedTheme === 'dark') {
        document.documentElement.setAttribute('data-theme', savedTheme);
      }
    } catch {
      // ignore
    }
  }, []);

  useEffect(() => {
    refreshState();
    window.addEventListener('pokox-state-changed', refreshState);
    return () => window.removeEventListener('pokox-state-changed', refreshState);
  }, [pathname, refreshState]);

  if (pathname === '/login') {
    return null;
  }

  return (
    <>
      <header
        className="poko-header"
        style={{
          position: 'sticky',
          top: 0,
          zIndex: 50,
          height: 56,
          background: 'var(--poko-surface)',
          borderBottom: '1px solid var(--poko-border)',
          display: 'flex',
          alignItems: 'center',
          justifyContent: 'space-between',
          gap: '0.75rem',
        }}
      >
        <div style={{ display: 'flex', alignItems: 'center', gap: '0.75rem', flex: 1, minWidth: 0 }}>
          <Link href="/home" aria-label="PokoX home" style={{ display: 'inline-flex', alignItems: 'center', gap: '0.45rem', flexShrink: 0 }}>
            <img src="/images/branding/pokox-logo.jpg" alt="" width={28} height={28} style={{ borderRadius: 6, objectFit: 'cover', display: 'block' }} />
            <span style={{ fontWeight: 800, fontSize: '0.95rem', letterSpacing: '0.04em', whiteSpace: 'nowrap' }}>POKOX</span>
          </Link>
          <nav aria-label="Primary" className="poko-desktop-nav">
            {NAV_ITEMS.map((item) => {
              const active =
                item.href === '/home'
                  ? pathname.startsWith('/home') || pathname.startsWith('/games')
                  : pathname.startsWith(item.href);
              return (
                <Link
                  key={item.href}
                  href={item.href}
                  style={{
                    display: 'inline-flex',
                    alignItems: 'center',
                    gap: '0.4rem',
                    height: 34,
                    padding: '0 0.75rem',
                    borderRadius: 8,
                    fontSize: '0.75rem',
                    fontWeight: 700,
                    letterSpacing: '0.04em',
                    color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                    background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                    border: active ? '1px solid var(--poko-border)' : '1px solid transparent',
                    whiteSpace: 'nowrap',
                  }}
                >
                  <NavIcon name={item.icon} />
                  <span>{item.label}</span>
                </Link>
              );
            })}
          </nav>

          <form
            action="/games"
            method="GET"
            style={{
              flex: '1 1 200px',
              maxWidth: 480,
              margin: '0 auto',
              minWidth: 0,
              display: 'flex',
            }}
          >
            <input
              name="q"
              type="search"
              placeholder="Search for games..."
              aria-label="Search for games"
              style={{
                width: '100%',
                height: 34,
                padding: '0 0.9rem',
                borderRadius: 999,
                border: '1px solid var(--poko-border)',
                background: 'var(--poko-surface-elevated)',
                color: 'var(--poko-text)',
                fontSize: '0.8125rem',
                outline: 'none',
              }}
            />
          </form>
        </div>

        <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', flexShrink: 0 }}>
          <div style={{ position: 'relative' }}>
            <button
              type="button"
              aria-label="Notifications"
              title="Notifications"
              onClick={() => { setNotificationsOpen((v) => !v); setAccountMenuOpen(false); }}
              className="poko-btn poko-btn-ghost"
              style={{ width: 34, height: 34, padding: 0, borderRadius: 999, cursor: 'pointer' }}
            >
              <svg width="16" height="16" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round" style={{ display: 'block' }}>
                <path d="M18 8a6 6 0 0 0-12 0c0 7-3 9-3 9h18s-3-2-3-9" />
                <path d="M13.7 21a2 2 0 0 1-3.4 0" />
              </svg>
            </button>
            {notificationsOpen && (
              <div className="poko-notifications-panel" role="dialog" aria-label="Notifications">
                <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.8125rem' }}>No new notifications.</p>
              </div>
            )}
          </div>

          <Link
            href="/app/wallet"
            title="Pokoins Balance"
            className="poko-btn poko-btn-ghost"
            style={{
              height: 34,
              padding: '0 0.75rem',
              borderRadius: 999,
              gap: '0.4rem',
            }}
          >
            <img
              src="/images/branding/pokoin.png"
              alt="Pokoins"
              width={16}
              height={16}
              style={{ borderRadius: '50%', objectFit: 'contain', display: 'block' }}
            />
            <span>{balance}</span>
          </Link>

          <Link
            href="/app/settings"
            aria-label="Settings"
            title="Settings"
            className="poko-btn poko-btn-ghost"
            style={{ width: 34, height: 34, padding: 0, borderRadius: 999 }}
          >
            <svg
              width="16"
              height="16"
              viewBox="0 0 24 24"
              fill="none"
              stroke="currentColor"
              strokeWidth="2"
              strokeLinecap="round"
              strokeLinejoin="round"
              style={{ display: 'block', flexShrink: 0 }}
            >
              <circle cx="12" cy="12" r="3" />
              <path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-4 0v-.09a1.65 1.65 0 0 0-1-1.51 1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1 0-4h.09a1.65 1.65 0 0 0 1.51-1 1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9a1.65 1.65 0 0 0 1.51 1H21a2 2 0 0 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1z" />
            </svg>
          </Link>

          {username ? (
            <div style={{ position: 'relative' }}>
              <button
                type="button"
                onClick={() => { setAccountMenuOpen((v) => !v); setNotificationsOpen(false); }}
                title="Account menu"
                className="poko-btn poko-btn-ghost"
                style={{ height: 34, padding: '0 0.75rem 0 0.3rem', borderRadius: 999, gap: '0.45rem', cursor: 'pointer' }}
              >
                <MiniCharacterAvatar headColor={avatarColors.head} torsoColor={avatarColors.torso} />
                <span className="poko-hide-xs">{username}</span>
              </button>
              {accountMenuOpen && (
                <div className="poko-account-menu" role="menu">
                  <Link href="/app" role="menuitem" onClick={() => setAccountMenuOpen(false)}>Profile</Link>
                  <Link href="/app/settings" role="menuitem" onClick={() => setAccountMenuOpen(false)}>Settings</Link>
                  <button
                    type="button"
                    role="menuitem"
                    onClick={() => {
                      setAccountMenuOpen(false);
                      fetch('/api/auth/logout', { method: 'POST' })
                        .then(() => {
                          window.dispatchEvent(new Event('pokox-state-changed'));
                          router.push('/login');
                          router.refresh();
                        })
                        .catch(() => {});
                    }}
                  >
                    Logout
                  </button>
                </div>
              )}
            </div>
          ) : (
            <Link
              href="/login"
              className="poko-btn poko-btn-blue"
              style={{
                height: 34,
                padding: '0 0.95rem',
                borderRadius: 999,
                position: 'relative',
                zIndex: 60,
                pointerEvents: 'auto',
              }}
            >
              Sign In
            </Link>
          )}
        </div>
      </header>

      <nav aria-label="Mobile" className="poko-mobile-nav">
        {NAV_ITEMS.map((item) => {
          const active =
            item.href === '/home'
              ? pathname.startsWith('/home') || pathname.startsWith('/games')
              : pathname.startsWith(item.href);
          return (
            <Link
              key={item.href}
              href={item.href}
              style={{
                display: 'flex',
                flexDirection: 'column',
                alignItems: 'center',
                justifyContent: 'center',
                gap: 3,
                fontSize: '0.6875rem',
                fontWeight: 700,
                color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
              }}
            >
              <NavIcon name={item.icon} />
              <span>{item.label}</span>
            </Link>
          );
        })}
      </nav>
    </>
  );
}
