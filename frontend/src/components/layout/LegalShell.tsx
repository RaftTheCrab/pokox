'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useEffect, useState } from 'react';
import { SocialLinks } from '@/components/layout/SocialLinks';
import { FLAT_LEGAL_NAV, LEGAL_NAV_SECTIONS } from '@/lib/legal/routes';

function LegalNavIcon({ slug }: { slug: string }) {
  const common = {
    width: 16,
    height: 16,
    viewBox: '0 0 24 24',
    fill: 'none',
    stroke: 'currentColor',
    strokeWidth: 1.85,
    strokeLinecap: 'round' as const,
    strokeLinejoin: 'round' as const,
    style: { flexShrink: 0, opacity: 0.88 },
    'aria-hidden': true,
  };

  if (slug === 'index') {
    return (
      <svg {...common}>
        <path d="M3 10.5 12 3l9 7.5" />
        <path d="M5 10v10h14V10" />
        <path d="M9 20v-6h6v6" />
      </svg>
    );
  }
  if (slug === 'privacy' || slug === 'childrens-privacy' || slug === 'dpia') {
    return (
      <svg {...common}>
        <path d="M12 3 4 6v6c0 5 3.4 8.5 8 9 4.6-.5 8-4 8-9V6l-8-3Z" />
      </svg>
    );
  }
  if (slug === 'dmca') {
    return (
      <svg {...common}>
        <circle cx="12" cy="12" r="9" />
        <path d="M15 9.5a4 4 0 1 0 0 5" />
      </svg>
    );
  }
  if (slug === 'virtual-currency' || slug === 'marketplace') {
    return (
      <svg {...common}>
        <rect x="3" y="6" width="18" height="12" rx="2" />
        <circle cx="12" cy="12" r="2.5" />
      </svg>
    );
  }
  if (slug === 'data-map') {
    return (
      <svg {...common}>
        <ellipse cx="12" cy="6" rx="7" ry="3" />
        <path d="M5 6v6c0 1.66 3.13 3 7 3s7-1.34 7-3V6" />
        <path d="M5 12v6c0 1.66 3.13 3 7 3s7-1.34 7-3v-6" />
      </svg>
    );
  }
  return (
    <svg {...common}>
      <path d="M14 2H6a2 2 0 0 0-2 2v16a2 2 0 0 0 2 2h12a2 2 0 0 0 2-2V8Z" />
      <path d="M14 2v6h6" />
      <path d="M8 13h8" />
      <path d="M8 17h5" />
    </svg>
  );
}

export function LegalShell({
  activeTitle,
  children,
}: {
  activeTitle?: string;
  children: React.ReactNode;
}) {
  const pathname = usePathname();
  const [sidebarOpen, setSidebarOpen] = useState(true);

  useEffect(() => {
    document.documentElement.setAttribute('data-legal', '1');
    return () => {
      document.documentElement.removeAttribute('data-legal');
    };
  }, []);

  const isActive = (href: string, slug: string, exact?: boolean) => {
    if (exact) return pathname === href;
    if (pathname === href) return true;
    if (pathname === `/legal/${slug}`) return true;
    return false;
  };

  const matched = FLAT_LEGAL_NAV.find((item) => isActive(item.href, item.slug, item.exact));
  const breadcrumb = activeTitle ?? matched?.label ?? 'Legal Hub';

  return (
    <div
      style={{
        display: 'flex',
        minHeight: '100dvh',
        background: 'var(--poko-bg)',
        color: 'var(--poko-text)',
        overflowX: 'hidden',
        ['--poko-sidebar-w' as string]: '264px',
      }}
    >
      <aside
        className={`poko-sidebar ${sidebarOpen ? 'expanded' : 'collapsed'}`}
        style={{
          top: 0,
          zIndex: 55,
          overflowY: 'auto',
        }}
        aria-label="Legal navigation"
      >
        <Link
          href="/legal"
          className="poko-brand"
          style={{
            height: 44,
            padding: '0 0.5rem',
            marginBottom: '0.5rem',
            justifyContent: sidebarOpen ? 'flex-start' : 'center',
            gap: '0.5rem',
            flexShrink: 0,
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
                LEGAL
              </span>
              <span style={{ fontSize: '0.68rem', fontWeight: 700, color: 'var(--poko-text-dim)', letterSpacing: '0.04em' }}>
                CENTER
              </span>
            </span>
          )}
        </Link>

        {LEGAL_NAV_SECTIONS.map((section, idx) => (
          <div
            key={section.title}
            style={{
              display: 'flex',
              flexDirection: 'column',
              gap: '0.12rem',
              marginTop: idx === 0 ? 0 : '0.85rem',
            }}
          >
            {sidebarOpen && (
              <div
                style={{
                  fontSize: '0.64rem',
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
              const active = isActive(item.href, item.slug, item.exact);
              return (
                <Link
                  key={item.href}
                  href={item.href}
                  className={active ? 'poko-sidebar-item active' : 'poko-sidebar-item'}
                  aria-current={active ? 'page' : undefined}
                  title={item.label}
                  style={{ fontSize: '0.82rem' }}
                >
                  <LegalNavIcon slug={item.slug} />
                  <span style={{ whiteSpace: 'normal', lineHeight: 1.25 }}>
                    {item.label}
                  </span>
                </Link>
              );
            })}
          </div>
        ))}

        <div className="poko-sidebar-divider" style={{ marginTop: 'auto' }} aria-hidden="true" />

        <Link href="/home" className="poko-sidebar-item" title="Back to PokoX">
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
            style={{ flexShrink: 0, opacity: 0.85 }}
          >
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
            <Link href="/legal" className="poko-creator-mobile-brand" aria-label="PokoX Legal">
              <img
                src="/images/branding/pokox-logo.svg"
                alt="PokoX"
                width={20}
                height={20}
                style={{ display: 'block' }}
              />
            </Link>
            <Link
              href="/legal"
              style={{
                fontSize: '0.82rem',
                fontWeight: 600,
                color: 'var(--poko-text-dim)',
                textDecoration: 'none',
                whiteSpace: 'nowrap',
              }}
            >
              Legal Center
            </Link>
            {breadcrumb !== 'Legal Hub' && (
              <>
                <span style={{ color: 'var(--poko-text-dim)', fontSize: '0.82rem' }}>/</span>
                <span
                  style={{
                    fontWeight: 700,
                    fontSize: '0.84rem',
                    color: 'var(--poko-text)',
                    whiteSpace: 'nowrap',
                    overflow: 'hidden',
                    textOverflow: 'ellipsis',
                  }}
                >
                  {breadcrumb}
                </span>
              </>
            )}
          </div>

          <div style={{ display: 'flex', alignItems: 'center', gap: '0.45rem', flexShrink: 0 }}>
            <Link
              href="/app/tickets"
              className="poko-btn poko-btn-ghost poko-hide-xs"
              style={{ height: 30, fontSize: '0.78rem', padding: '0 0.7rem' }}
            >
              Contact Support
            </Link>
            <Link
              href="/home"
              className="poko-btn poko-btn-blue"
              style={{ height: 30, fontSize: '0.78rem', padding: '0 0.8rem' }}
            >
              Back to PokoX
            </Link>
          </div>
        </header>

        <div className="poko-creator-body" style={{ minWidth: 0 }}>
          <nav aria-label="Legal mobile" className="poko-creator-mobile-nav">
            {FLAT_LEGAL_NAV.map((item) => {
              const active = isActive(item.href, item.slug, item.exact);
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
          </nav>

          <div style={{ flex: 1, minWidth: 0, padding: '1.5rem clamp(1rem, 2.5vw, 2rem) 2.5rem' }}>{children}</div>
        </div>

        <footer className="poko-footer" style={{ paddingLeft: 'clamp(1rem, 2.5vw, 2rem)' }}>
          <div className="poko-footer-inner">
            <div className="poko-footer-links">
              <Link href="/home">PokoX</Link>
              <Link href="/legal">Legal Hub</Link>
              <Link href="/terms">Terms</Link>
              <Link href="/privacy">Privacy</Link>
              <Link href="/dmca">DMCA</Link>
              <Link href="/app/tickets">Support</Link>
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
