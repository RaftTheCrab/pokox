'use client';

import Link from 'next/link';
import { usePathname, useRouter } from 'next/navigation';
import { useEffect, useRef, useState, useSyncExternalStore } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { useSession } from '@/components/auth/SessionProvider';
import { isLegalRoute } from '@/lib/legal/routes';
import { setDrawerOpen, subscribeDrawer, isDrawerOpen } from '@/lib/shell/drawer';
import { TOP_NAV_ITEMS } from '@/lib/shell/nav-items';

type SidebarIconKey = 'home' | 'profile' | 'messages' | 'friends' | 'avatar' | 'inventory' | 'communities';

const PRIMARY_ITEMS: ReadonlyArray<{ href: string; label: string; iconKey: SidebarIconKey; exact?: boolean }> = [
  { href: '/home', label: 'Home', iconKey: 'home' },
  { href: '/app', label: 'Profile', iconKey: 'profile', exact: true },
  { href: '/messages', label: 'Messages', iconKey: 'messages' },
  { href: '/social', label: 'Friends', iconKey: 'friends' },
  { href: '/avatar', label: 'Avatar', iconKey: 'avatar' },
  { href: '/inventory', label: 'Inventory', iconKey: 'inventory' },
  { href: '/communities', label: 'Communities', iconKey: 'communities' },
];

const SAVED_ACCOUNTS_KEY = 'pokox_saved_accounts_v1';

interface SavedAccount {
  username: string;
  head?: string;
  torso?: string;
}

function readSavedAccounts(): SavedAccount[] {
  try {
    const raw = localStorage.getItem(SAVED_ACCOUNTS_KEY);
    if (!raw) return [];
    const parsed = JSON.parse(raw);
    return Array.isArray(parsed)
      ? parsed.filter((item): item is SavedAccount => Boolean(item && typeof item.username === 'string'))
      : [];
  } catch {
    return [];
  }
}

function saveAccount(entry: SavedAccount): SavedAccount[] {
  const existing = readSavedAccounts().filter((a) => a.username.toLowerCase() !== entry.username.toLowerCase());
  const next = [entry, ...existing].slice(0, 5);
  try {
    localStorage.setItem(SAVED_ACCOUNTS_KEY, JSON.stringify(next));
  } catch {
    // ignore
  }
  return next;
}

function NavSvgIcon({ iconKey }: { iconKey: SidebarIconKey }) {
  const props = {
    width: 19,
    height: 19,
    viewBox: '0 0 24 24',
    fill: 'none',
    stroke: 'currentColor',
    strokeWidth: 1.85,
    strokeLinecap: 'round' as const,
    strokeLinejoin: 'round' as const,
    style: { flexShrink: 0, opacity: 0.9 },
    'aria-hidden': true,
  };

  switch (iconKey) {
    case 'home':
      return (
        <svg {...props}>
          <path d="M3 10.5 12 3l9 7.5" />
          <path d="M5 9.5V20a1 1 0 0 0 1 1h4v-6h4v6h4a1 1 0 0 0 1-1V9.5" />
        </svg>
      );
    case 'profile':
      return (
        <svg {...props}>
          <circle cx="12" cy="8" r="4" />
          <path d="M4 20c0-3.5 3.6-6 8-6s8 2.5 8 6" />
        </svg>
      );
    case 'messages':
      return (
        <svg {...props}>
          <path d="M4 6a2 2 0 0 1 2-2h12a2 2 0 0 1 2 2v9a2 2 0 0 1-2 2H8l-4 4V6Z" />
          <path d="M8 9h8" />
          <path d="M8 13h5" />
        </svg>
      );
    case 'friends':
      return (
        <svg {...props}>
          <circle cx="9" cy="8" r="3.5" />
          <path d="M2.5 20c0-3 2.9-5.2 6.5-5.2s6.5 2.2 6.5 5.2" />
          <path d="M16 11a3 3 0 1 0-1-5.8" />
          <path d="M18 15c2.2.6 3.5 2.3 3.5 5" />
        </svg>
      );
    case 'avatar':
      return (
        <svg {...props}>
          <path d="M9 4 12 6.5 15 4l4 2.5-1.6 4.1-2.4-1V20H9V9.6l-2.4 1L5 6.5 9 4Z" />
        </svg>
      );
    case 'inventory':
      return (
        <svg {...props}>
          <path d="M5 8a3 3 0 0 1 3-3h8a3 3 0 0 1 3 3v10a2 2 0 0 1-2 2H7a2 2 0 0 1-2-2V8Z" />
          <path d="M9 5V4a3 3 0 0 1 6 0v1" />
          <path d="M9 12h6" />
        </svg>
      );
    case 'communities':
      return (
        <svg {...props}>
          <circle cx="12" cy="7" r="3" />
          <circle cx="5.5" cy="9.5" r="2.2" />
          <circle cx="18.5" cy="9.5" r="2.2" />
          <path d="M6.5 19.5c0-3 2.5-5.2 5.5-5.2s5.5 2.2 5.5 5.2" />
          <path d="M2.2 19c0-2 1.3-3.6 3-4.2" />
          <path d="M21.8 19c0-2-1.3-3.6-3-4.2" />
        </svg>
      );
  }
}

// Primary nav item — shared by the desktop rail and the drawer (identical
// active-state rules, one markup path).
function PrimaryNavItem({
  item,
  pathname,
  username,
}: {
  item: (typeof PRIMARY_ITEMS)[number];
  pathname: string;
  username: string | null;
}) {
  const resolvedHref =
    item.iconKey === 'profile' && username
      ? `/users/${encodeURIComponent(username)}`
      : item.href;
  const active =
    item.iconKey === 'profile'
      ? pathname === '/app' || (username !== null && pathname.toLowerCase() === `/users/${encodeURIComponent(username).toLowerCase()}`)
      : item.exact
        ? pathname === item.href
        : pathname === item.href || pathname.startsWith(`${item.href}/`);

  return (
    <Link
      href={resolvedHref}
      className={active ? 'poko-sidebar-item active' : 'poko-sidebar-item'}
      aria-current={active ? 'page' : undefined}
      title={item.label}
    >
      <NavSvgIcon iconKey={item.iconKey} />
      <span>{item.label}</span>
    </Link>
  );
}

export function SidebarNav() {
  const pathname = usePathname();
  const router = useRouter();
  const [expanded, setExpanded] = useState(true);
  const { username, avatarColors } = useSession();
  const [switcherOpen, setSwitcherOpen] = useState(false);
  const [savedAccounts, setSavedAccounts] = useState<SavedAccount[]>([]);
  // ≤960px drawer state (shared with the Navbar hamburger trigger).
  const drawerOpen = useSyncExternalStore(subscribeDrawer, isDrawerOpen, () => false);
  const drawerRef = useRef<HTMLDivElement | null>(null);
  const drawerCloseRef = useRef<HTMLButtonElement | null>(null);
  const lastFocusedRef = useRef<HTMLElement | null>(null);

  useEffect(() => {
    if (username) {
      setSavedAccounts(
        saveAccount({
          username,
          head: avatarColors.head,
          torso: avatarColors.torso,
        }),
      );
    } else {
      setSavedAccounts(readSavedAccounts());
    }
  }, [username, avatarColors.head, avatarColors.torso]);

  useEffect(() => {
    try {
      const saved = localStorage.getItem('pokox_sidebar');
      if (saved === 'collapsed' || saved === 'expanded') {
        setExpanded(saved === 'expanded');
        document.documentElement.setAttribute('data-sidebar', saved);
      }
    } catch {
      // ignore
    }
    setSavedAccounts(readSavedAccounts());
  }, []);

  useEffect(() => {
    function handleKey(e: KeyboardEvent) {
      if (e.key === 'Escape') {
        setSwitcherOpen(false);
        setDrawerOpen(false);
      }
    }
    document.addEventListener('keydown', handleKey);
    return () => document.removeEventListener('keydown', handleKey);
  }, []);

  // Drawer focus management (WCAG 2.4.3/2.4.11): focus moves into the drawer
  // on open and returns to the trigger (the Navbar hamburger) on close.
  useEffect(() => {
    if (drawerOpen) {
      lastFocusedRef.current = document.activeElement instanceof HTMLElement ? document.activeElement : null;
      drawerCloseRef.current?.focus();
    } else {
      lastFocusedRef.current?.focus();
      lastFocusedRef.current = null;
    }
  }, [drawerOpen]);

  // Navigating from a drawer link closes it — the page is the destination.
  useEffect(() => {
    setDrawerOpen(false);
  }, [pathname]);

  // Basic focus trap: Tab cycles inside the drawer while it is open.
  function handleDrawerKeyDown(e: React.KeyboardEvent) {
    if (e.key !== 'Tab') return;
    const focusables = drawerRef.current?.querySelectorAll<HTMLElement>('a[href], button:not([disabled]), input');
    if (!focusables || focusables.length === 0) return;
    const first = focusables[0];
    const last = focusables[focusables.length - 1];
    if (e.shiftKey && document.activeElement === first) {
      e.preventDefault();
      last.focus();
    } else if (!e.shiftKey && document.activeElement === last) {
      e.preventDefault();
      first.focus();
    }
  }

  function toggleExpanded() {
    setExpanded((prev) => {
      const next = !prev;
      try {
        localStorage.setItem('pokox_sidebar', next ? 'expanded' : 'collapsed');
      } catch {
        // ignore
      }
      document.documentElement.setAttribute('data-sidebar', next ? 'expanded' : 'collapsed');
      if (!next) setSwitcherOpen(false);
      return next;
    });
  }

  async function handleSignOut() {
    setSwitcherOpen(false);
    await fetch('/api/auth/logout', { method: 'POST' });
    window.dispatchEvent(new Event('pokox-state-changed'));
    router.push('/login');
    router.refresh();
  }

  if (pathname === '/login' || pathname.startsWith('/app/studio') || isLegalRoute(pathname)) {
    return null;
  }

  const otherAccounts = savedAccounts.filter(
    (a) => !username || a.username.toLowerCase() !== username.toLowerCase(),
  );

  return (
    <>
      {/* Container styling migrated to Tailwind utilities (OD-1 PR1). The
          poko-sidebar / collapsed classes stay as state hooks for the item
          rules in sidebar-od2.css (kept until the PR3 shell rework). */}
      <nav
        aria-label="Portal"
        className={`poko-sidebar fixed bottom-0 left-0 top-header z-40 hidden min-[961px]:flex flex-col gap-[0.12rem] border-r border-border-muted bg-bg transition-[width] duration-[150ms] ease-[ease] ${
          expanded
            ? 'w-sidebar items-stretch px-[0.55rem] py-[0.65rem]'
            : 'w-sidebar-collapsed items-center px-[0.45rem] py-[0.75rem]'
        } ${expanded ? 'expanded' : 'collapsed'}`}
      >
        {/* Profile header with centered-modal account switcher chevron */}
        <div
          className={`mb-[0.2rem] flex items-center gap-2 ${
            expanded ? 'justify-between px-[0.35rem] pt-[0.45rem] pb-[0.8rem]' : 'justify-center pt-[0.35rem] pb-[0.7rem]'
          }`}
        >
          <Link
            href={username ? '/app' : '/login'}
            title={username ?? 'Sign in'}
            className="poko-sidebar-profile-link flex min-w-0 items-center gap-[0.65rem] rounded-[10px] no-underline text-text"
            style={{
              flex: expanded ? 1 : undefined,
              padding: expanded ? '0.35rem 0.45rem' : '0.2rem',
            }}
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
              size={expanded ? 42 : 34}
            />
            {expanded && (
              <div style={{ minWidth: 0, display: 'flex', flexDirection: 'column', gap: 1 }}>
                <span
                  style={{
                    fontSize: '0.88rem',
                    fontWeight: 700,
                    lineHeight: 1.2,
                    whiteSpace: 'nowrap',
                    overflow: 'hidden',
                    textOverflow: 'ellipsis',
                  }}
                >
                  {username ?? 'Guest'}
                </span>
                <span
                  style={{
                    fontSize: '0.74rem',
                    color: 'var(--poko-text-muted)',
                    lineHeight: 1.2,
                    whiteSpace: 'nowrap',
                    overflow: 'hidden',
                    textOverflow: 'ellipsis',
                  }}
                >
                  {username ? `@${username}` : 'Not signed in'}
                </span>
              </div>
            )}
          </Link>

          {expanded && (
            <button
              type="button"
              aria-label="Switch accounts"
              onClick={() => setSwitcherOpen(true)}
              style={{
                width: 30,
                height: 30,
                borderRadius: '50%',
                border: 0,
                background: 'var(--poko-surface-elevated)',
                color: 'var(--poko-text-muted)',
                display: 'inline-flex',
                alignItems: 'center',
                justifyContent: 'center',
                flexShrink: 0,
                cursor: 'pointer',
              }}
            >
              <svg
                width={13}
                height={13}
                viewBox="0 0 12 12"
                fill="none"
                stroke="currentColor"
                strokeWidth={1.8}
                strokeLinecap="round"
                strokeLinejoin="round"
                aria-hidden="true"
              >
                <path d="M2.5 4.5 6 8l3.5-3.5" />
              </svg>
            </button>
          )}
        </div>

        {PRIMARY_ITEMS.map((item) => (
          <PrimaryNavItem key={item.href} item={item} pathname={pathname} username={username} />
        ))}

        <button
          type="button"
          className="poko-sidebar-item"
          onClick={toggleExpanded}
          aria-label={expanded ? 'Hide sidebar' : 'Show sidebar'}
          title={expanded ? 'Hide sidebar' : 'Show sidebar'}
          style={{ marginTop: 'auto', background: 'transparent', cursor: 'pointer' }}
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
            style={{ flexShrink: 0, opacity: 0.85, transform: expanded ? 'none' : 'rotate(180deg)' }}
          >
            <path d="m15 18-6-6 6-6" />
          </svg>
          <span>Hide sidebar</span>
        </button>
      </nav>

      {/* ≤960px navigation drawer (OD-1 PR3) — replaces the former bottom
          strip. Hidden ≥961px so only one nav is ever in the a11y tree. */}
      <div
        className={`poko-drawer-scrim min-[961px]:hidden ${drawerOpen ? 'open' : ''}`}
        onClick={() => setDrawerOpen(false)}
        aria-hidden="true"
      />
      <div
        ref={drawerRef}
        id="poko-nav-drawer"
        role="dialog"
        aria-modal="true"
        aria-label="Navigation menu"
        aria-hidden={!drawerOpen}
        onKeyDown={handleDrawerKeyDown}
        className={`poko-drawer min-[961px]:hidden ${drawerOpen ? 'open' : ''}`}
      >
        <div className="mb-2 flex items-center justify-between">
          <span className="text-[0.95rem] font-extrabold text-text">Menu</span>
          <button
            ref={drawerCloseRef}
            type="button"
            aria-label="Close navigation menu"
            className="poko-icon-btn"
            onClick={() => setDrawerOpen(false)}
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
              <path d="M18 6 6 18" />
              <path d="m6 6 12 12" />
            </svg>
          </button>
        </div>

        <Link
          href={username ? '/app' : '/login'}
          title={username ?? 'Sign in'}
          className="poko-sidebar-profile-link mb-1 flex min-w-0 items-center gap-[0.65rem] rounded-[10px] p-[0.35rem] no-underline text-text"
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
            size={36}
          />
          <div className="flex min-w-0 flex-col gap-[1px]">
            <span className="block truncate text-[0.88rem] font-bold leading-[1.2]">{username ?? 'Guest'}</span>
            <span className="block truncate text-[0.74rem] leading-[1.2] text-text-muted">
              {username ? `@${username}` : 'Not signed in'}
            </span>
          </div>
        </Link>

        <form action="/games" method="GET" className="poko-header-search mb-2" role="search" onSubmit={() => setDrawerOpen(false)}>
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
          <input name="q" type="search" placeholder="Search" aria-label="Search PokoX" autoComplete="off" />
        </form>

        {PRIMARY_ITEMS.map((item) => (
          <PrimaryNavItem key={item.href} item={item} pathname={pathname} username={username} />
        ))}

        <div className="poko-sidebar-divider" role="presentation" />

        {TOP_NAV_ITEMS.map((item) => {
          const active = pathname === item.href || pathname.startsWith(`${item.href}/`);
          return (
            <Link
              key={item.href}
              href={item.href}
              className={active ? 'poko-sidebar-item active' : 'poko-sidebar-item'}
              aria-current={active ? 'page' : undefined}
            >
              <span>{item.label}</span>
            </Link>
          );
        })}
      </div>

      {/* Centered Switch Accounts modal */}
      {switcherOpen && (
        <div
          role="dialog"
          aria-modal="true"
          aria-label="Switch accounts"
          onClick={() => setSwitcherOpen(false)}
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
              maxWidth: 400,
              background: 'var(--poko-surface)',
              border: '1px solid var(--poko-border)',
              borderRadius: 12,
              padding: '1.25rem',
              boxShadow: '0 24px 60px rgba(0, 0, 0, 0.6)',
              display: 'flex',
              flexDirection: 'column',
              gap: '0.85rem',
            }}
          >
            <div style={{ display: 'flex', alignItems: 'center', justifyContent: 'space-between' }}>
              <h2 style={{ margin: 0, fontSize: '1.1rem', fontWeight: 700 }}>Switch accounts</h2>
              <button
                type="button"
                aria-label="Close"
                onClick={() => setSwitcherOpen(false)}
                style={{
                  width: 30,
                  height: 30,
                  borderRadius: '50%',
                  border: 0,
                  background: 'transparent',
                  color: 'var(--poko-text-muted)',
                  fontSize: '1.25rem',
                  lineHeight: 1,
                  cursor: 'pointer',
                }}
              >
                ×
              </button>
            </div>

            {username && (
              <div
                style={{
                  display: 'flex',
                  alignItems: 'center',
                  justifyContent: 'space-between',
                  gap: '0.75rem',
                  padding: '0.65rem 0.75rem',
                  borderRadius: 12,
                  background: 'var(--poko-surface-elevated)',
                }}
              >
                <div style={{ display: 'flex', alignItems: 'center', gap: '0.65rem', minWidth: 0 }}>
                  <PokoHeadshot
                    headColor={avatarColors.head}
                    torsoColor={avatarColors.torso}
                    armsColor={avatarColors.arms}
                    legsColor={avatarColors.legs}
                    armLColor={avatarColors.armL}
                    armRColor={avatarColors.armR}
                    legLColor={avatarColors.legL}
                    legRColor={avatarColors.legR}
                    size={38}
                  />
                  <div style={{ minWidth: 0 }}>
                    <div style={{ fontWeight: 700, fontSize: '0.9rem' }}>{username}</div>
                    <div style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>@{username}</div>
                  </div>
                </div>
                <span
                  aria-label="Active account"
                  style={{
                    width: 22,
                    height: 22,
                    borderRadius: '50%',
                    background: 'var(--poko-text)',
                    color: 'var(--poko-bg)',
                    display: 'inline-flex',
                    alignItems: 'center',
                    justifyContent: 'center',
                    fontSize: '0.75rem',
                    fontWeight: 800,
                    flexShrink: 0,
                  }}
                >
                  ✓
                </span>
              </div>
            )}

            {otherAccounts.map((acc) => (
              <Link
                key={acc.username}
                href={`/login?username=${encodeURIComponent(acc.username)}`}
                onClick={() => setSwitcherOpen(false)}
                style={{
                  display: 'flex',
                  alignItems: 'center',
                  justifyContent: 'space-between',
                  padding: '0.65rem 0.75rem',
                  borderRadius: 12,
                  background: 'var(--poko-bg)',
                  border: '1px solid var(--poko-border-muted)',
                  color: 'var(--poko-text)',
                  textDecoration: 'none',
                }}
              >
                <span style={{ fontWeight: 600, fontSize: '0.88rem' }}>{acc.username}</span>
                <span style={{ fontSize: '0.75rem', color: 'var(--poko-text-muted)' }}>Switch</span>
              </Link>
            ))}

            <Link
              href="/login"
              onClick={() => setSwitcherOpen(false)}
              className="poko-btn poko-btn-ghost"
              style={{ width: '100%', height: 40, borderRadius: 10 }}
            >
              {username ? 'Add an account' : 'Sign in'}
            </Link>

            {username && (
              <button
                type="button"
                onClick={handleSignOut}
                className="poko-btn poko-btn-outline"
                style={{ width: '100%', height: 38, borderRadius: 8, color: 'var(--poko-danger)' }}
              >
                Log out
              </button>
            )}
          </div>
        </div>
      )}
    </>
  );
}
