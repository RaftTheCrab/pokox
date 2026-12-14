import Link from 'next/link';

export default function NotFound() {
  return (
    <main
      style={{
        minHeight: '100dvh',
        display: 'flex',
        flexDirection: 'column',
        alignItems: 'center',
        justifyContent: 'center',
        gap: '0.9rem',
        textAlign: 'center',
        padding: '1.25rem',
      }}
    >
      <h1 style={{ margin: 0, fontSize: '1.6rem' }}>This page wandered off.</h1>
      <p style={{ margin: 0, color: 'var(--poko-text-muted)' }}>
        The page you were looking for doesn&apos;t exist.
      </p>
      <Link href="/home" className="poko-btn poko-btn-blue">
        Back to PokoX
      </Link>
    </main>
  );
}
