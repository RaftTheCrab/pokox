'use client';

import Link from 'next/link';
import { usePathname } from 'next/navigation';

export function Footer() {
  const pathname = usePathname();
  if (pathname === '/login') {
    return null;
  }

  return (
    <footer
      style={{
        marginTop: 'auto',
        padding: '0.85rem 1rem',
        borderTop: '1px solid var(--poko-border)',
        textAlign: 'center',
        fontSize: '0.75rem',
        color: 'var(--poko-text-muted)',
      }}
    >
      <div
        style={{
          display: 'flex',
          justifyContent: 'center',
          flexWrap: 'wrap',
          gap: '1rem',
          marginBottom: '0.25rem',
        }}
      >
        <Link href="/docs">Help</Link>
        <Link href="/status">Status</Link>
        <Link href="/download">Download Apps</Link>
        <Link href="/terms">Terms</Link>
        <Link href="/privacy">Privacy</Link>
        <Link href="/dmca">Legal &amp; DMCA</Link>
      </div>
      <div style={{ color: 'var(--poko-text-dim)', fontSize: '0.6875rem' }}>
        © 2026 PokoX. · 13+
      </div>
    </footer>
  );
}
