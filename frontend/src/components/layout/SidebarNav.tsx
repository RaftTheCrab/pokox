'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';

const ITEMS = [
  { href: '/home', label: 'Home', icon: 'home' as const },
  { href: '/store', label: 'Store', icon: 'store' as const },
  { href: '/avatar', label: 'Avatar', icon: 'avatar' as const },
  { href: '/app/studio', label: 'Create', icon: 'create' as const },
  { href: '/social', label: 'Social', icon: 'social' as const },
  { href: '/social', label: 'Chat', icon: 'chat' as const },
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
    case 'chat':
      return (
        <svg {...common}>
          <path d="M21 15a2 2 0 0 1-2 2H7l-4 4V5a2 2 0 0 1 2-2h14a2 2 0 0 1 2 2z" />
        </svg>
      );
  }
}

/**
 * OD-1 D2: Roblox-style left icon rail for the home page.
 * Desktop (>=1024px): fixed icon rail. Below 1024px it hides entirely —
 * the Navbar top bar and its mobile nav already cover navigation.
 */
export function SidebarNav() {
  const pathname = usePathname();

  return (
    <nav aria-label="Portal" className="poko-sidebar">
      {ITEMS.map((item, index) => {
        const active =
          item.label === 'Chat' ? false : item.href === '/home' ? pathname.startsWith('/home') || pathname.startsWith('/games') : pathname.startsWith(item.href);
        return (
          <Link
            key={`${item.href}-${item.label}`}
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
