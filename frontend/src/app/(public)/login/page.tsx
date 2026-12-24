import Link from 'next/link';
import { LoginForm } from '@/features/auth/components/LoginForm';
import { AuthTokenPin } from '@/components/layout/AuthTokenPin';
import { MosaicBackdrop } from '@/components/layout/MosaicBackdrop';

export default function LoginPage() {
  return (
    <main
      className="poko-mosaic-shell"
      style={{
        overflowX: 'hidden',
        overflowY: 'auto',
        height: '100%',
        display: 'flex',
        flexDirection: 'column',
        alignItems: 'center',
        justifyContent: 'space-between',
        padding: '1.25rem',
      }}
    >
      <AuthTokenPin />
      <script
        dangerouslySetInnerHTML={{
          __html: "document.documentElement.setAttribute('data-auth-pin','1');",
        }}
      />
      <MosaicBackdrop />

      <div />

      <div style={{ position: 'relative', zIndex: 1, width: '100%', maxWidth: 380, display: 'flex', flexDirection: 'column', alignItems: 'center' }}>
        <Link
          href="/home"
          aria-label="PokoX"
          style={{
            display: 'inline-flex',
            alignItems: 'center',
            gap: '0.16rem',
            marginBottom: '1.5rem',
          }}
        >
          <img
            src="/images/branding/pokox-logo.svg"
            alt="P"
            width={32}
            height={32}
            style={{ display: 'block', marginTop: -1 }}
          />
          <span style={{ fontWeight: 800, fontSize: 24, letterSpacing: '0.03em', lineHeight: 1 }}>OKOX</span>
        </Link>

        <h1
          style={{
            position: 'absolute',
            width: 1,
            height: 1,
            padding: 0,
            margin: -1,
            overflow: 'hidden',
            clip: 'rect(0, 0, 0, 0)',
            whiteSpace: 'nowrap',
            border: 0,
          }}
        >
          Sign in to PokoX
        </h1>

        <LoginForm />
      </div>

      <footer style={{ position: 'relative', zIndex: 1, textAlign: 'center', marginTop: '1rem' }}>
        <div
          style={{
            fontSize: '0.75rem',
            color: 'var(--poko-text-muted)',
            display: 'flex',
            justifyContent: 'center',
            gap: '1.1rem',
            flexWrap: 'wrap',
          }}
        >
          <Link href="/terms">Terms of Use</Link>
          <Link href="/privacy">Privacy Policy</Link>
          <Link href="/dmca">DMCA &amp; Safety</Link>
        </div>
        <p style={{ margin: '0.35rem 0 0', fontSize: '0.6875rem', color: 'var(--poko-text-dim)' }}>
          © 2026 PokoX.
        </p>
      </footer>
    </main>
  );
}
