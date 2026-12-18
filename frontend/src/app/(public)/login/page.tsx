import Link from 'next/link';
import { LoginForm } from '@/features/auth/components/LoginForm';
import { AuthTokenPin } from '@/components/layout/AuthTokenPin';

export default function LoginPage() {
  return (
    <main
      style={{
        position: 'relative',
        overflowX: 'hidden',
        overflowY: 'auto',
        height: '100%',
        display: 'flex',
        flexDirection: 'column',
        alignItems: 'center',
        justifyContent: 'space-between',
        padding: '1rem',
      }}
    >
      <AuthTokenPin />
      <script
        dangerouslySetInnerHTML={{
          __html: "document.documentElement.setAttribute('data-auth-pin','1');",
        }}
      />
      {/* Decorative blocky grid emblem (login page only) */}
      <svg
        aria-hidden="true"
        viewBox="0 0 160 120"
        width={180}
        height={135}
        style={{
          position: 'fixed',
          right: 36,
          bottom: 42,
          pointerEvents: 'none',
          opacity: 0.14,
          transform: 'rotate(8deg)',
          zIndex: 0,
        }}
      >
        <rect x="8" y="8" width="144" height="104" rx="12" fill="none" stroke="var(--poko-text-muted)" strokeWidth="4" />
        <line x1="56" y1="8" x2="56" y2="112" stroke="var(--poko-text-muted)" strokeWidth="3" />
        <line x1="104" y1="8" x2="104" y2="112" stroke="var(--poko-text-muted)" strokeWidth="3" />
        <line x1="8" y1="60" x2="152" y2="60" stroke="var(--poko-text-muted)" strokeWidth="3" />
      </svg>

      <div />

      <div style={{ position: 'relative', zIndex: 1, width: '100%', maxWidth: 380, display: 'flex', flexDirection: 'column', alignItems: 'center' }}>
        <Link
          href="/home"
          aria-label="PokoX"
          style={{
            display: 'inline-flex',
            alignItems: 'center',
            gap: '0.14rem',
            marginBottom: '1.5rem',
          }}
        >
          <img
            src="/images/branding/pokox-logo.svg"
            alt="P"
            width={30}
            height={30}
            style={{ display: 'block', marginTop: -1 }}
          />
          <span style={{ fontWeight: 800, fontSize: 23, letterSpacing: '0.02em', lineHeight: 1 }}>OKOX</span>
        </Link>

        <LoginForm />
      </div>

      <footer style={{ position: 'relative', zIndex: 1, textAlign: 'center', marginTop: '1rem' }}>
        <div
          style={{
            fontSize: '0.75rem',
            color: 'var(--poko-text-muted)',
            display: 'flex',
            justifyContent: 'center',
            gap: '1rem',
            flexWrap: 'wrap',
          }}
        >
          <Link href="/terms">Terms of Use</Link>
          <Link href="/privacy">Privacy Policy</Link>
          <Link href="/dmca">DMCA &amp; Safety</Link>
        </div>
        <p style={{ margin: '0.35rem 0 0', fontSize: '0.6875rem', color: 'var(--poko-text-dim)' }}>
          © 2026 PokoX. · 13+
        </p>
      </footer>
    </main>
  );
}
