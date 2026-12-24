'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useEffect, useRef, useState } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { hydrateAppearance } from '@/lib/theme/appearance';
import { useSession } from '@/components/auth/SessionProvider';

const TOP_NAV_ITEMS = [
  { href: '/games', label: 'Discover' },
  { href: '/store', label: 'Marketplace' },
  { href: '/app/studio', label: 'Create' },
  { href: '/app/wallet', label: 'Pokoins' },
];

const MOBILE_NAV_ITEMS = [
  { href: '/home', label: 'Home', icon: '/icons/poko/ui/home.png' },
  { href: '/games', label: 'Discover', icon: '/icons/poko/ui/discover.png' },
  { href: '/store', label: 'Store', icon: '/icons/poko/ui/marketplace.png' },
  { href: '/avatar', label: 'Avatar', icon: '/icons/poko/ui/avatar.png' },
  { href: '/social', label: 'Friends', icon: '/icons/poko/ui/friends.png' },
];

const QUICK_SEARCH_LINKS = [
  { label: 'Discover', href: '/games' },
  { label: 'Marketplace', href: '/store' },
  { label: 'Avatar', href: '/avatar' },
  { label: 'Creator Hub', href: '/app/studio' },
  { label: 'Docs', href: '/docs' },
];

export function Navbar() {
  const pathname = usePathname();
  const { username, balance, avatarColors } = useSession();
  const [notificationsOpen, setNotificationsOpen] = useState(false);
  const [walletOpen, setWalletOpen] = useState(false);
  const [searchQuery, setSearchQuery] = useState('');
  const [searchOpen, setSearchOpen] = useState(false);
  const [searchMatches, setSearchMatches] = useState<Array<{ word: string; title: string; category: string }>>([]);
  const searchWrapRef = useRef<HTMLDivElement | null>(null);
  const rightWrapRef = useRef<HTMLDivElement | null>(null);

  useEffect(() => {
    hydrateAppearance();
  }, []);

  useEffect(() => {
    const q = searchQuery.trim();
    if (!q || !searchOpen) {
      setSearchMatches([]);
      return;
    }
    const controller = new AbortController();
    const timer = setTimeout(() => {
      fetch(`/api/search?q=${encodeURIComponent(q)}`, { signal: controller.signal })
        .then((r) => r.json() as Promise<{ experiences?: Array<{ word: string; title: string; category: string }> }>)
        .then((data) => {
          setSearchMatches(Array.isArray(data.experiences) ? data.experiences : []);
        })
        .catch(() => {});
    }, 180);
    return () => {
      clearTimeout(timer);
      controller.abort();
    };
  }, [searchQuery, searchOpen]);

  useEffect(() => {
    function handleOutside(e: MouseEvent) {
      if (searchWrapRef.current && !searchWrapRef.current.contains(e.target as Node)) {
        setSearchOpen(false);
      }
      if (rightWrapRef.current && !rightWrapRef.current.contains(e.target as Node)) {
        setNotificationsOpen(false);
        setWalletOpen(false);
      }
    }
    function handleKey(e: KeyboardEvent) {
      if (e.key === 'Escape') {
        setSearchOpen(false);
        setNotificationsOpen(false);
        setWalletOpen(false);
      }
    }
    document.addEventListener('mousedown', handleOutside);
    document.addEventListener('keydown', handleKey);
    return () => {
      document.removeEventListener('mousedown', handleOutside);
      document.removeEventListener('keydown', handleKey);
    };
  }, []);

  if (pathname === '/login' || pathname.startsWith('/app/studio')) {
    return null;
  }

  const trimmed = searchQuery.trim();
  const scopedItems = trimmed
    ? [
        { label: trimmed, scope: 'in Experiences', href: `/games?q=${encodeURIComponent(trimmed)}` },
        { label: trimmed, scope: 'in Marketplace', href: `/store?q=${encodeURIComponent(trimmed)}` },
        { label: trimmed, scope: 'in Creator Store', href: `/app/studio/assets?q=${encodeURIComponent(trimmed)}` },
        { label: trimmed, scope: 'in Documentation', href: `/docs?topic=faq` },
      ]
    : [];

  return (
    <>
      <header className="poko-header">
        <div className="poko-header-left">
          <Link href="/home" aria-label="PokoX home" className="poko-brand">
            <img src="/images/branding/pokox-logo.svg" alt="P" width={22} height={22} style={{ display: 'block', marginTop: -1 }} />
            <span className="poko-brand-text">OKOX</span>
          </Link>

          <nav aria-label="Primary" className="poko-desktop-nav">
            {TOP_NAV_ITEMS.map((item) => {
              const active = pathname === item.href || pathname.startsWith(`${item.href}/`);
              return (
                <Link
                  key={item.href}
                  href={item.href}
                  className={active ? 'poko-topnav-link active' : 'poko-topnav-link'}
                >
                  {item.label}
                </Link>
              );
            })}
          </nav>
        </div>

        {/* Expanding scoped search bar */}
        <div
          ref={searchWrapRef}
          className={`poko-header-search-wrap ${searchOpen ? 'focused' : ''}`}
        >
          <form
            action="/games"
            method="GET"
            className="poko-header-search"
            onSubmit={() => setSearchOpen(false)}
          >
            <svg
              width={14}
              height={14}
              viewBox="0 0 24 24"
              fill="none"
              stroke="currentColor"
              strokeWidth={2}
              strokeLinecap="round"
              strokeLinejoin="round"
              aria-hidden="true"
              style={{ position: 'absolute', left: '0.65rem', opacity: 0.65, pointerEvents: 'none' }}
            >
              <circle cx="11" cy="11" r="7" />
              <path d="m20 20-3.5-3.5" />
            </svg>
            <input
              name="q"
              type="search"
              value={searchQuery}
              onChange={(e) => setSearchQuery(e.target.value)}
              onFocus={() => setSearchOpen(true)}
              placeholder="Search"
              aria-label="Search PokoX"
              autoComplete="off"
            />
          </form>

          {searchOpen && (
            <div className="poko-search-dropdown" role="listbox" aria-label="Search suggestions">
              {trimmed ? (
                <>
                  {searchMatches.map((game) => (
                    <Link
                      key={game.word}
                      href={`/games/${game.word}`}
                      className="poko-search-option"
                      onClick={() => setSearchOpen(false)}
                    >
                      <span className="poko-search-query">{game.title}</span>
                      <span className="poko-search-scope">{game.category}</span>
                    </Link>
                  ))}
                  {scopedItems.map((item) => (
                    <Link
                      key={item.href + item.scope}
                      href={item.href}
                      className="poko-search-option"
                      onClick={() => setSearchOpen(false)}
                    >
                      <img
                        src="/icons/poko/common/search.png"
                        alt=""
                        width={13}
                        height={13}
                        className="poko-icon-img"
                        style={{ opacity: 0.65 }}
                      />
                      <span className="poko-search-query">{item.label}</span>
                      <span className="poko-search-scope">{item.scope}</span>
                    </Link>
                  ))}
                </>
              ) : (
                <>
                  <div className="poko-search-heading">Jump to</div>
                  {QUICK_SEARCH_LINKS.map((item) => (
                    <Link
                      key={item.href}
                      href={item.href}
                      className="poko-search-option"
                      onClick={() => setSearchOpen(false)}
                    >
                      <span style={{ fontWeight: 600, color: 'var(--poko-text)' }}>{item.label}</span>
                    </Link>
                  ))}
                </>
              )}
            </div>
          )}
        </div>

        <div ref={rightWrapRef} className="poko-header-right">
          {username ? (
            <Link
              href="/app"
              title="Profile"
              className="poko-header-user-btn"
              style={{ textDecoration: 'none' }}
            >
              <PokoHeadshot
                headColor={avatarColors.head}
                torsoColor={avatarColors.torso}
                armsColor={avatarColors.arms}
                legsColor={avatarColors.legs}
                size={22}
              />
              <span className="poko-hide-xs">{username}</span>
            </Link>
          ) : null}

          <div style={{ position: 'relative' }}>
            <button
              type="button"
              aria-label="Notifications"
              title="Notifications"
              onClick={() => { setNotificationsOpen((v) => !v); setWalletOpen(false); }}
              className="poko-icon-btn"
            >
              <svg
                width={16}
                height={16}
                viewBox="0 0 24 24"
                fill="none"
                stroke="currentColor"
                strokeWidth={1.85}
                strokeLinecap="round"
                strokeLinejoin="round"
                aria-hidden="true"
              >
                <path d="M18 8a6 6 0 0 0-12 0c0 7-3 9-3 9h18s-3-2-3-9" />
                <path d="M13.73 21a2 2 0 0 1-3.46 0" />
              </svg>
            </button>
            {notificationsOpen && (
              <div className="poko-notifications-panel" role="dialog" aria-label="Notifications">
                <p style={{ margin: 0, color: 'var(--poko-text-muted)', fontSize: '0.8rem' }}>No new notifications.</p>
              </div>
            )}
          </div>

          <div style={{ position: 'relative' }}>
            <button
              type="button"
              title="Pokoins Balance"
              onClick={() => { setWalletOpen((v) => !v); setNotificationsOpen(false); }}
              className="poko-header-currency"
              style={{ border: 0, cursor: 'pointer' }}
            >
              <img
                src="/images/branding/pokoin.png"
                alt="Pokoins"
                width={15}
                height={15}
                style={{ borderRadius: '50%', objectFit: 'contain', display: 'block' }}
              />
              <span>{username ? balance : '—'}</span>
            </button>
            {walletOpen && (
              <div className="poko-account-menu" role="menu" aria-label="Pokoins menu">
                <Link href="/app/wallet" role="menuitem" onClick={() => setWalletOpen(false)}>
                  My Transactions
                </Link>
                <Link href="/app/wallet" role="menuitem" onClick={() => setWalletOpen(false)}>
                  Wallet Balance
                </Link>
              </div>
            )}
          </div>

          <Link href="/app/settings" aria-label="Settings" title="Settings" className="poko-icon-btn">
            <svg
              width={16}
              height={16}
              viewBox="0 0 24 24"
              fill="none"
              stroke="currentColor"
              strokeWidth={1.85}
              strokeLinecap="round"
              strokeLinejoin="round"
              aria-hidden="true"
            >
              <circle cx="12" cy="12" r="3" />
              <path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.85 1 1.51 1H21a2 2 0 0 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1Z" />
            </svg>
          </Link>

          {!username && (
            <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 28, padding: '0 0.75rem', fontSize: '0.78rem' }}>
              Sign In
            </Link>
          )}
        </div>
      </header>

      <nav aria-label="Mobile" className="poko-mobile-nav">
        {MOBILE_NAV_ITEMS.map((item) => {
          const active = pathname === item.href || pathname.startsWith(`${item.href}/`);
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
                fontWeight: 600,
                color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
              }}
            >
              <img src={item.icon} alt="" width={18} height={18} className="poko-icon-img" style={{ opacity: active ? 1 : 0.7 }} />
              <span>{item.label}</span>
            </Link>
          );
        })}
      </nav>
    </>
  );
}
