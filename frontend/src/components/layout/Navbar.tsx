'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useCallback, useEffect, useRef, useState, useSyncExternalStore } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { hydrateAppearance } from '@/lib/theme/appearance';
import { EmptyState } from '@/components/ui/EmptyState';
import { notificationsEmptyState } from '@/lib/ui/empty-states';
import { Skeleton } from '@/components/ui/Skeleton';
import { isLegalRoute } from '@/lib/legal/routes';
import { toggleDrawer, subscribeDrawer, isDrawerOpen } from '@/lib/shell/drawer';
import { TOP_NAV_ITEMS } from '@/lib/shell/nav-items';

const QUICK_SEARCH_LINKS = [
  { label: 'Discover', href: '/games' },
  { label: 'Marketplace', href: '/store' },
  { label: 'Avatar', href: '/avatar' },
  { label: 'Creator Hub', href: '/app/studio' },
  { label: 'Docs', href: '/docs' },
];

export function Navbar() {
  const pathname = usePathname();
  // Data layer from main's OD-1 D3 build: per-component fetch +
  // pokox-state-changed, no SessionProvider in this component (spec D3).
  const [username, setUsername] = useState<string | null>(null);
  // Null until a signed-in session reports a balance — the signed-out header
  // renders a dash, never a fabricated 0 (OD-1 D3).
  const [balance, setBalance] = useState<number | null>(null);
  const [unreadCount, setUnreadCount] = useState(0);
  const [notifications, setNotifications] = useState<
    { id: string; type: string; payload: Record<string, string>; createdAt: string }[]
  >([]);
  // Full four-color shape — /api/auth/session returns DEFAULT_AVATAR-shaped
  // avatarColors (head/torso/arms/legs), which PokoHeadshot consumes.
  const [avatarColors, setAvatarColors] = useState<{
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
  const [sessionLoading, setSessionLoading] = useState(true);
  const [notificationsOpen, setNotificationsOpen] = useState(false);
  const [walletOpen, setWalletOpen] = useState(false);
  const [searchQuery, setSearchQuery] = useState('');
  const [searchOpen, setSearchOpen] = useState(false);
  const [searchMatches, setSearchMatches] = useState<Array<{ word: string; title: string; category: string }>>([]);
  const searchWrapRef = useRef<HTMLDivElement | null>(null);
  const rightWrapRef = useRef<HTMLDivElement | null>(null);
  // The ≤960px drawer lives in SidebarNav; this flag only drives the
  // hamburger's aria-expanded state.
  const drawerOpen = useSyncExternalStore(subscribeDrawer, isDrawerOpen, () => false);

  const refreshState = useCallback(() => {
    // The badge rides the same per-component fetch + pokox-state-changed
    // pattern as the session state — no SessionProvider (spec D3). It is
    // fired alongside the session read, not chained after it.
    fetch('/api/player/notifications', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; unread?: number }>)
      .then((data) => {
        setUnreadCount(data.authenticated && typeof data.unread === 'number' ? data.unread : 0);
      })
      .catch(() => {});
    return fetch('/api/auth/session', { cache: 'no-store' })
      .then(
        (r) =>
          r.json() as Promise<{
            authenticated: boolean;
            user: { username: string } | null;
            balance?: number;
            avatarColors?: { head: string; torso: string; arms?: string; legs?: string };
          }>,
      )
      .then((data) => {
        setUsername(data.authenticated && data.user ? data.user.username : null);
        setBalance(data.authenticated && typeof data.balance === 'number' ? data.balance : null);
        if (data.avatarColors) {
          setAvatarColors((prev) => ({
            ...prev,
            head: data.avatarColors!.head,
            torso: data.avatarColors!.torso,
            ...(data.avatarColors!.arms !== undefined ? { arms: data.avatarColors!.arms } : {}),
            ...(data.avatarColors!.legs !== undefined ? { legs: data.avatarColors!.legs } : {}),
          }));
        }
      })
      .catch(() => {});
  }, []);

  useEffect(() => {
    // hydrateAppearance covers main's inline pokox_theme restore and the
    // laptop tree's accent-preset restore on top of it.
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
    refreshState().finally(() => setSessionLoading(false));
    window.addEventListener('pokox-state-changed', refreshState);
    return () => window.removeEventListener('pokox-state-changed', refreshState);
  }, [pathname, refreshState]);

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

  if (pathname === '/login' || pathname.startsWith('/app/studio') || isLegalRoute(pathname)) {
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
      {/* Shell styling on Tailwind utilities (OD-1 PR1/PR3); the search
          dropdown and panels stay in header-search.css. Breakpoints: 960px
          drawer switch, 640px two-row compression (utilities row + links row,
          per the Roblox 390px reference). */}
      <header className="fixed inset-x-0 top-0 z-50 flex h-header flex-wrap items-center justify-between gap-3 bg-bg px-4 max-[640px]:h-[var(--poko-header-h-compact)] max-[640px]:px-3 border-b border-border-muted">
        <div className="flex shrink-0 items-center gap-2">
          {/* Drawer trigger (≤960px): the bottom strip it replaces was the
              only nav here; the drawer in SidebarNav takes over. Display
              toggling lives in sidebar-od2.css because the unlayered
              .poko-icon-btn rule would beat a display utility. */}
          <button
            type="button"
            className="poko-icon-btn poko-drawer-trigger"
            aria-label="Open navigation menu"
            aria-controls="poko-nav-drawer"
            aria-expanded={drawerOpen}
            onClick={toggleDrawer}
          >
            <svg
              width={17}
              height={17}
              viewBox="0 0 24 24"
              fill="none"
              stroke="currentColor"
              strokeWidth={1.85}
              strokeLinecap="round"
              strokeLinejoin="round"
              aria-hidden="true"
            >
              <path d="M4 6h16" />
              <path d="M4 12h16" />
              <path d="M4 18h16" />
            </svg>
          </button>
          <Link href="/home" aria-label="PokoX home" className="inline-flex shrink-0 items-center gap-[0.14rem] pr-1">
            <img src="/images/branding/pokox-logo.svg" alt="P" width={22} height={22} style={{ display: 'block', marginTop: -1 }} />
            <span className="text-base font-extrabold leading-none tracking-[0.04em] text-text">OKOX</span>
          </Link>

          <nav aria-label="Primary" className="flex items-center gap-[0.2rem] max-[960px]:hidden">
            {TOP_NAV_ITEMS.map((item) => {
              const active = pathname === item.href || pathname.startsWith(`${item.href}/`);
              return (
                <Link
                  key={item.href}
                  href={item.href}
                  className={`inline-flex h-8 items-center whitespace-nowrap rounded-md px-[0.7rem] text-[0.9rem] font-medium transition-[color,background-color] duration-[100ms] ease-[ease] ${
                    active
                      ? 'bg-secondary text-text'
                      : 'text-text-muted hover:bg-elevated hover:text-text'
                  }`}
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
          className={`poko-header-search-wrap max-[640px]:hidden ${searchOpen ? 'focused' : ''}`}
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
              className="pointer-events-none absolute left-[0.65rem] opacity-65"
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
                        className="poko-icon-img opacity-65"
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
                      <span className="font-semibold text-text">{item.label}</span>
                    </Link>
                  ))}
                </>
              )}
            </div>
          )}
        </div>

        <div ref={rightWrapRef} className="flex shrink-0 items-center gap-1">
          {username ? (
            <Link
              href={`/users/${encodeURIComponent(username)}`}
              title="Profile"
              className="poko-header-user-btn"
              style={{ textDecoration: 'none' }}
            >
              <PokoHeadshot
                headColor={avatarColors.head}
                torsoColor={avatarColors.torso}
                armsColor={avatarColors.arms}
                legsColor={avatarColors.legs}
                armLColor={avatarColors.armL}
                armRColor={avatarColors.armR}
                legLColor={avatarColors.legL}
                legRColor={avatarColors.legR}
                size={22}
              />
              <span className="max-[640px]:hidden">{username}</span>
            </Link>
          ) : null}

          {username && (
            <div className="relative">
              <button
                type="button"
                aria-label={`Notifications${unreadCount > 0 ? ` (${unreadCount} unread)` : ''}`}
                title="Notifications"
                onClick={() => {
                  const opening = !notificationsOpen;
                  setNotificationsOpen((v) => !v);
                  setWalletOpen(false);
                  if (opening) {
                    fetch('/api/player/notifications', { cache: 'no-store' })
                      .then(
                        (r) =>
                          r.json() as Promise<{
                            authenticated: boolean;
                            notifications?: {
                              id: string;
                              type: string;
                              payload: Record<string, string>;
                              createdAt: string;
                            }[];
                          }>,
                      )
                      .then((data) => {
                        if (!data.authenticated) return;
                        setNotifications(data.notifications ?? []);
                        // Opening the panel is the read event: the badge
                        // clears and the rows flip server-side. A failed
                        // mark-read leaves the panel usable — the next open
                        // retries.
                        fetch('/api/player/notifications', {
                          method: 'POST',
                          headers: { 'content-type': 'application/json' },
                          body: '{}',
                        })
                          .then(() => setUnreadCount(0))
                          .catch(() => {});
                      })
                      .catch(() => {});
                  }
                }}
                className="poko-icon-btn relative"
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
                {unreadCount > 0 && (
                  <span
                    aria-hidden="true"
                    className="absolute right-[2px] top-[2px] h-[15px] min-w-[15px] rounded-full bg-brand-red px-1 text-center text-[0.625rem] font-bold leading-[15px] text-on-accent"
                  >
                    {unreadCount > 9 ? '9+' : unreadCount}
                  </span>
                )}
              </button>
              {notificationsOpen && (
                <div className="poko-notifications-panel" role="dialog" aria-label="Notifications">
                  {notifications.length === 0 ? (
                    <EmptyState
                      variant="panel"
                      icon={
                        <svg width="18" height="18" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2" strokeLinecap="round" strokeLinejoin="round">
                          <path d="M18 8a6 6 0 0 0-12 0c0 7-3 9-3 9h18s-3-2-3-9" />
                          <path d="M13.7 21a2 2 0 0 1-3.4 0" />
                        </svg>
                      }
                      {...notificationsEmptyState()}
                    />
                  ) : (
                    <ul className="m-0 flex list-none flex-col gap-[0.35rem] p-0">
                      {notifications.map((n) => (
                        <li key={n.id} className="text-[0.8125rem] leading-[1.35] text-text">
                          {n.type === 'friend'
                            ? `${n.payload.actor ?? 'Someone'} added you as a friend.`
                            : `${n.payload.actor ?? 'Someone'} favorited ${n.payload.title ?? n.payload.game ?? 'your world'}.`}
                        </li>
                      ))}
                    </ul>
                  )}
                </div>
              )}
            </div>
          )}

          <div className="relative">
            <button
              type="button"
              title={balance === null ? 'Sign in to see your Pokoins' : 'Pokoins Balance'}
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
              {/* Signed-out renders a dash — a 0 would imply an empty wallet
                  rather than no session (OD-1 D3). The skeleton covers the
                  initial session fetch so the counter does not flash a dash. */}
              <span>
                {sessionLoading ? (
                  <Skeleton variant="block" width={28} height={16} radius={999} />
                ) : balance === null ? (
                  '—'
                ) : (
                  balance
                )}
              </span>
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

        {/* ≤640px second row: the four primary links, evenly spread per the
            Roblox 390px responsive reference. */}
        <nav
          aria-label="Primary mobile"
          className="hidden h-[38px] w-full basis-full items-center justify-around border-t border-border-muted max-[640px]:flex"
        >
          {TOP_NAV_ITEMS.map((item) => {
            const active = pathname === item.href || pathname.startsWith(`${item.href}/`);
            return (
              <Link
                key={item.href}
                href={item.href}
                className={`inline-flex h-full min-h-6 items-center px-2 text-[0.8125rem] font-semibold ${
                  active ? 'text-text' : 'text-text-muted'
                }`}
              >
                {item.label}
              </Link>
            );
          })}
        </nav>
      </header>

    </>
  );
}
