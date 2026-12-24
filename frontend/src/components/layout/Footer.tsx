'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';
import { SocialLinks } from '@/components/layout/SocialLinks';

export function Footer() {
  const pathname = usePathname();
  if (pathname === '/login' || pathname.startsWith('/app/studio')) {
    return null;
  }

  return (
    <footer className="poko-footer">
      <div className="poko-footer-inner">
        <div className="poko-footer-links">
          <Link href="/docs">Help</Link>
          <Link href="/status">Status</Link>
          <Link href="/download">Download Apps</Link>
          <Link href="/terms">Terms</Link>
          <Link href="/privacy">Privacy</Link>
          <Link href="/dmca">Legal &amp; DMCA</Link>
        </div>
        <div className="poko-footer-divider" aria-hidden="true" />
        <SocialLinks />
        <div className="poko-footer-meta">
          © 2026 PokoX. All rights reserved.
        </div>
      </div>
    </footer>
  );
}
