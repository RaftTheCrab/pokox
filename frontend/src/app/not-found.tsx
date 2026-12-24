import Link from 'next/link';

export default function NotFound() {
  return (
    <main className="poko-system-page">
      <div className="poko-system-code">404</div>
      <h1 className="poko-system-title">Page not found</h1>
      <p className="poko-system-desc">
        The page you are looking for does not exist or may have been moved.
      </p>
      <div className="poko-system-actions">
        <Link href="/home" className="poko-btn poko-btn-blue">
          Back to Home
        </Link>
        <Link href="/games" className="poko-btn poko-btn-ghost">
          Discover
        </Link>
      </div>
    </main>
  );
}
