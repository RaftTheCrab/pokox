'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useEffect, useState } from 'react';
import { PokoHeadshot } from '@/components/portal/PokoHeadshot';
import { SocialLinks } from '@/components/layout/SocialLinks';
import { useSession } from '@/components/auth/SessionProvider';

interface NavSection {
  title: string;
  items: ReadonlyArray<{ href: string; label: string; iconKey: string; exact?: boolean }>;
}

const CREATOR_SECTIONS: ReadonlyArray<NavSection> = [
  {
    title: 'CREATE',
    items: [
      { href: '/app/studio', label: 'Creations', iconKey: 'grid', exact: true },
      { href: '/app/studio/assets', label: 'Creator Store', iconKey: 'store' },
    ],
  },
  {
    title: 'DEVELOP',
    items: [
      { href: '/app/studio/analytics', label: 'Analytics', iconKey: 'chart' },
      { href: '/app/studio/releases', label: 'Releases', iconKey: 'release' },
      { href: '/app/studio/keys', label: 'Access Keys', iconKey: 'key' },
      { href: '/docs?topic=mute', label: 'Documentation', iconKey: 'book' },
    ],
  },
];

const FLAT_NAV = CREATOR_SECTIONS.flatMap((s) => s.items);

function StudioNavIcon({ iconKey }: { iconKey: string }) {
  const common = {
    width: 17,
    height: 17,
    viewBox: '0 0 24 24',
    fill: 'none',
    stroke: 'currentColor',
    strokeWidth: 1.85,
    strokeLinecap: 'round' as const,
    strokeLinejoin: 'round' as const,
    style: { flexShrink: 0, opacity: 0.9 },
    'aria-hidden': true,
  };
  if (iconKey === 'grid') {
    return (
      <svg {...common}>
        <rect x="3" y="3" width="7" height="7" rx="1.5" />
        <rect x="14" y="3" width="7" height="7" rx="1.5" />
        <rect x="3" y="14" width="7" height="7" rx="1.5" />
        <rect x="14" y="14" width="7" height="7" rx="1.5" />
      </svg>
    );
  }
  if (iconKey === 'store') {
    return (
      <svg {...common}>
        <path d="M3 9h18l-1.5-5h-15L3 9Z" />
        <path d="M5 9v11h14V9" />
        <path d="M9 20v-6h6v6" />
      </svg>
    );
  }
  if (iconKey === 'chart') {
    return (
      <svg {...common}>
        <path d="M4 19h16" />
        <path d="M7 15v-4" />
        <path d="M12 15V7" />
        <path d="M17 15v-6" />
      </svg>
    );
  }
  if (iconKey === 'release') {
    return (
      <svg {...common}>
        <path d="M12 3v12" />
        <path d="m7 10 5 5 5-5" />
        <path d="M5 20h14" />
      </svg>
    );
  }
  if (iconKey === 'key') {
    return (
      <svg {...common}>
        <circle cx="8" cy="12" r="4" />
        <path d="M12 12h9" />
        <path d="M18 12v3" />
        <path d="M21 12v2" />
      </svg>
    );
  }
  return (
    <svg {...common}>
      <path d="M4 5.5A2.5 2.5 0 0 1 6.5 3H20v17H6.5A2.5 2.5 0 0 0 4 22V5.5Z" />
      <path d="M4 18.5A2.5 2.5 0 0 1 6.5 16H20" />
    </svg>
  );
}

export function CreatorShell({ children }: { children: React.ReactNode }) {
  const pathname = usePathname();
  const [sidebarOpen, setSidebarOpen] = useState(true);
  const { username, avatarColors } = useSession();

  useEffect(() => {
    document.documentElement.setAttribute('data-studio', '1');
    return () => {
      document.documentElement.removeAttribute('data-studio');
    };
  }, []);

  const isActive = (href: string, exact?: boolean) => {
    if (href.startsWith('/docs')) return false;
    return exact ? pathname === href : pathname === href || pathname.startsWith(`${href}/`);
  };

  const breadcrumb = pathname.startsWith('/app/studio/assets')
    ? 'Creator Store'
    : pathname.startsWith('/app/studio/analytics')
      ? 'Analytics'
      : pathname.startsWith('/app/studio/releases')
        ? 'Releases'
        : pathname.startsWith('/app/studio/keys')
          ? 'Access Keys'
          : pathname.startsWith('/app/studio/games/')
            ? 'Experience'
            : 'Creations';

  return (
    <div
      style={{
        display: 'flex',
        minHeight: '100dvh',
        background: 'var(--poko-bg)',
        color: 'var(--poko-text)',
        overflowX: 'hidden',
      }}
    >
      <aside
        className={`poko-sidebar ${sidebarOpen ? 'expanded' : 'collapsed'}`}
        style={{ top: 0, zIndex: 55 }}
        aria-label="Creator navigation"
      >
        <Link
          href="/app/studio"
          className="poko-brand"
          style={{
            height: 44,
            padding: '0 0.5rem',
            marginBottom: '0.5rem',
            justifyContent: sidebarOpen ? 'flex-start' : 'center',
            gap: '0.5rem',
          }}
        >
          <img
            src="/images/branding/pokox-logo.svg"
            alt="PokoX"
            width={22}
            height={22}
            style={{ display: 'block', flexShrink: 0 }}
          />
          {sidebarOpen && (
            <span style={{ display: 'flex', alignItems: 'baseline', gap: '0.35rem', minWidth: 0 }}>
              <span className="poko-brand-text" style={{ fontSize: '0.88rem', letterSpacing: '0.04em' }}>
                CREATOR
              </span>
              <span style={{ fontSize: '0.68rem', fontWeight: 700, color: 'var(--poko-text-dim)', letterSpacing: '0.04em' }}>
                HUB
              </span>
            </span>
          )}
        </Link>

        {CREATOR_SECTIONS.map((section, idx) => (
          <div key={section.title} style={{ display: 'flex', flexDirection: 'column', gap: '0.15rem', marginTop: idx === 0 ? 0 : '0.85rem' }}>
            {sidebarOpen && (
              <div
                style={{
                  fontSize: '0.66rem',
                  fontWeight: 700,
                  letterSpacing: '0.07em',
                  color: 'var(--poko-text-dim)',
                  padding: '0 0.7rem 0.25rem',
                }}
              >
                {section.title}
              </div>
            )}
            {section.items.map((item) => {
              const active = isActive(item.href, item.exact);
              return (
                <Link
                  key={item.href}
                  href={item.href}
                  className={active ? 'poko-sidebar-item active' : 'poko-sidebar-item'}
                  aria-current={active ? 'page' : undefined}
                  title={item.label}
                >
                  <StudioNavIcon iconKey={item.iconKey} />
                  <span>{item.label}</span>
                </Link>
              );
            })}
          </div>
        ))}

        <div className="poko-sidebar-divider" style={{ marginTop: 'auto' }} aria-hidden="true" />

        <Link href="/home" className="poko-sidebar-item" title="Back to PokoX">
          <svg width={16} height={16} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.85} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true" style={{ flexShrink: 0, opacity: 0.85 }}>
            <path d="m15 18-6-6 6-6" />
          </svg>
          <span>Back to PokoX</span>
        </Link>
        <button
          type="button"
          className="poko-sidebar-item"
          onClick={() => setSidebarOpen((v) => !v)}
          aria-label={sidebarOpen ? 'Hide sidebar' : 'Show sidebar'}
          title={sidebarOpen ? 'Hide sidebar' : 'Show sidebar'}
          style={{ background: 'transparent', cursor: 'pointer' }}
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
            style={{ flexShrink: 0, opacity: 0.85, transform: sidebarOpen ? 'none' : 'rotate(180deg)' }}
          >
            <path d="m15 18-6-6 6-6" />
          </svg>
          <span>Hide sidebar</span>
        </button>
      </aside>

      <div className={`poko-creator-main ${sidebarOpen ? '' : 'sidebar-collapsed'}`} style={{ minWidth: 0 }}>
        <header className="poko-creator-header" style={{ height: 48 }}>
          <div style={{ display: 'flex', alignItems: 'center', gap: '0.5rem', minWidth: 0 }}>
            <Link href="/app/studio" className="poko-creator-mobile-brand" aria-label="PokoX Creator">
              <img
                src="/images/branding/pokox-logo.svg"
                alt="PokoX"
                width={20}
                height={20}
                style={{ display: 'block' }}
              />
            </Link>
            <Link href="/app/studio" style={{ fontSize: '0.82rem', fontWeight: 600, color: 'var(--poko-text-dim)', textDecoration: 'none', whiteSpace: 'nowrap' }}>
              Creator Hub
            </Link>
            <span style={{ color: 'var(--poko-text-dim)', fontSize: '0.82rem' }}>/</span>
            <span style={{ fontWeight: 700, fontSize: '0.84rem', color: 'var(--poko-text)', whiteSpace: 'nowrap', overflow: 'hidden', textOverflow: 'ellipsis' }}>
              {breadcrumb}
            </span>
          </div>

          <div style={{ display: 'flex', alignItems: 'center', gap: '0.35rem', flexShrink: 0 }}>
            <Link
              href="/communities"
              className="poko-btn poko-btn-ghost poko-hide-xs"
              style={{ height: 30, fontSize: '0.78rem', padding: '0 0.7rem' }}
            >
              Communities
            </Link>
            {username ? (
              <Link href={`/users/${encodeURIComponent(username)}`} className="poko-header-user-btn" title="Profile">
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
                <span className="poko-hide-xs">{username}</span>
              </Link>
            ) : (
              <Link href="/login" className="poko-btn poko-btn-blue" style={{ height: 30, padding: '0 0.75rem', fontSize: '0.78rem' }}>
                Sign In
              </Link>
            )}

            <Link
              href="/app/settings"
              className="poko-icon-btn"
              aria-label="Settings"
              title="Settings"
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
                <circle cx="12" cy="12" r="3" />
                <path d="M19.4 15a1.65 1.65 0 0 0 .33 1.82l.06.06a2 2 0 1 1-2.83 2.83l-.06-.06a1.65 1.65 0 0 0-1.82-.33 1.65 1.65 0 0 0-1 1.51V21a2 2 0 0 1-4 0v-.09A1.65 1.65 0 0 0 9 19.4a1.65 1.65 0 0 0-1.82.33l-.06.06a2 2 0 1 1-2.83-2.83l.06-.06a1.65 1.65 0 0 0 .33-1.82 1.65 1.65 0 0 0-1.51-1H3a2 2 0 0 1 0-4h.09A1.65 1.65 0 0 0 4.6 9a1.65 1.65 0 0 0-.33-1.82l-.06-.06a2 2 0 1 1 2.83-2.83l.06.06a1.65 1.65 0 0 0 1.82.33H9a1.65 1.65 0 0 0 1-1.51V3a2 2 0 0 1 4 0v.09a1.65 1.65 0 0 0 1 1.51 1.65 1.65 0 0 0 1.82-.33l.06-.06a2 2 0 1 1 2.83 2.83l-.06.06a1.65 1.65 0 0 0-.33 1.82V9c.26.6.85 1 1.51 1H21a2 2 0 0 1 0 4h-.09a1.65 1.65 0 0 0-1.51 1Z" />
              </svg>
            </Link>
          </div>
        </header>

        <div className="poko-creator-body" style={{ minWidth: 0 }}>
          <nav aria-label="Creator mobile" className="poko-creator-mobile-nav">
            {FLAT_NAV.map((item) => {
              const active = isActive(item.href, item.exact);
              return (
                <Link
                  key={item.href}
                  href={item.href}
                  className={active ? 'poko-creator-mobile-link active' : 'poko-creator-mobile-link'}
                >
                  {item.label}
                </Link>
              );
            })}
            <Link href="/home" className="poko-creator-mobile-link">
              PokoX
            </Link>
          </nav>

          <div style={{ flex: 1, minWidth: 0 }}>{children}</div>
        </div>

        <footer className="poko-footer" style={{ paddingLeft: 'clamp(1rem, 2.5vw, 2rem)' }}>
          <div className="poko-footer-inner">
            <div className="poko-footer-links">
              <Link href="/home">PokoX</Link>
              <Link href="/app/studio/assets">Creator Store</Link>
              <Link href="/docs">Docs</Link>
              <Link href="/status">Status</Link>
              <Link href="/terms">Terms</Link>
              <Link href="/privacy">Privacy</Link>
            </div>
            <div className="poko-footer-divider" aria-hidden="true" />
            <SocialLinks />
            <div className="poko-footer-meta">© 2026 PokoX. All rights reserved.</div>
          </div>
        </footer>
      </div>
    </div>
  );
}
