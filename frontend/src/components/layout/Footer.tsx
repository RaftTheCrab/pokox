'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { SocialLinks } from '@/components/layout/SocialLinks';
import { isLegalRoute } from '@/lib/legal/routes';

// Styling migrated to Tailwind utilities (OD-1 PR1). The .poko-footer* classes
// stay in globals.css only for the Creator Hub and Legal Center shells, which
// render their own footers until the shell rework (PR3) migrates them.
export function Footer() {
  const pathname = usePathname();
  if (pathname === '/login' || pathname.startsWith('/app/studio') || isLegalRoute(pathname)) {
    return null;
  }

  const footerLinks = [
    { href: '/docs', label: 'Help' },
    { href: '/status', label: 'Status' },
    { href: '/download', label: 'Download Apps' },
    { href: '/terms', label: 'Terms' },
    { href: '/privacy', label: 'Privacy' },
    { href: '/legal', label: 'Legal' },
    { href: '/dmca', label: 'DMCA' },
  ];

  return (
    <footer className="relative z-[2] mt-auto border-t border-border-muted bg-bg px-[clamp(1rem,2vw,1.5rem)] pt-[0.45rem] pb-[3.25rem]">
      <div className="flex w-full min-h-[28px] flex-row flex-wrap items-center justify-between gap-x-[1.25rem] gap-y-2">
        <div className="flex flex-wrap items-center gap-x-[0.9rem] gap-y-1 text-[0.72rem] font-medium text-text-muted">
          {footerLinks.map((link) => (
            <Link
              key={link.href}
              href={link.href}
              className="transition-[color] duration-[120ms] ease-[ease] hover:text-text"
            >
              {link.label}
            </Link>
          ))}
        </div>
        <div className="hidden" aria-hidden="true" />
        <SocialLinks />
        <div className="whitespace-nowrap text-[0.7rem] text-text-dim">
          © 2026 PokoX. All rights reserved.
        </div>
      </div>
    </footer>
  );
}
