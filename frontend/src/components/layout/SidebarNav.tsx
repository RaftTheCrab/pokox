'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { useEffect, useState } from 'react';

const ITEMS = [
  { href: '/home', label: 'Home', icon: 'home' as const },
  { href: '/store', label: 'Store', icon: 'store' as const },
  { href: '/avatar', label: 'Avatar', icon: 'avatar' as const },
  { href: '/app/studio', label: 'Create', icon: 'create' as const },
  { href: '/social', label: 'Social', icon: 'social' as const },
];

function Icon({ name }: { name: (typeof ITEMS)[number]['icon'] }) {
  const common = {
    width: 20,
    height: 20,
    viewBox: '0 0 24 24',
    fill: 'none',
    stroke: 'currentColor',
    strokeWidth: 2,
    strokeLinecap: 'round' as const,
    strokeLinejoin: 'round' as const,
    style: { display: 'block' as const },
  };

  switch (name) {
    case 'home':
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
          <path d="M12 20h9" />
          <path d="M16.5 3.5a2.1 2.1 0 0 1 3 3L7 19l-4 1 1-4z" />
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

/**
 * OD-2 D1: persistent collapsible sidebar mounted in the root layout.
 * Desktop (>=1024px): labeled sidebar, collapsible to an icon rail
 * (preference persisted in localStorage). Below 1024px it hides - the
 * Navbar top bar and its mobile nav cover navigation. Hidden on /login.
 */
export function SidebarNav() {
  const pathname = usePathname();
  const [expanded, setExpanded] = useState(true);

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
  }, []);

  function toggleExpanded() {
    setExpanded((prev) => {
      const next = !prev;
      try {
        localStorage.setItem('pokox_sidebar', next ? 'expanded' : 'collapsed');
      } catch {
        // ignore
      }
      document.documentElement.setAttribute('data-sidebar', next ? 'expanded' : 'collapsed');
      return next;
    });
  }

  if (pathname === '/login') {
    return null;
  }

  const isActive = (href: string) =>
    href === '/home'
      ? pathname.startsWith('/home') || pathname.startsWith('/games')
      : pathname.startsWith(href);

  return (
    <nav aria-label="Portal" className={`poko-sidebar ${expanded ? 'expanded' : 'collapsed'}`}>
      <button
        type="button"
        className="poko-sidebar-toggle"
        onClick={toggleExpanded}
        aria-label={expanded ? 'Collapse sidebar' : 'Expand sidebar'}
        title={expanded ? 'Collapse sidebar' : 'Expand sidebar'}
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
          style={{ display: 'block' }}
        >
          {expanded ? <path d="m15 18-6-6 6-6" /> : <path d="m9 18 6-6-6-6" />}
        </svg>
      </button>
      {ITEMS.map((item) => {
        const active = isActive(item.href);
        return (
          <Link
            key={item.href}
            href={item.href}
            className={active ? 'poko-sidebar-item active' : 'poko-sidebar-item'}
            aria-current={active ? 'page' : undefined}
            title={item.label}
          >
            <Icon name={item.icon} />
            <span>{item.label}</span>
          </Link>
        );
      })}
    </nav>
  );
}
