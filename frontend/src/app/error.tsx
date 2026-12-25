'use client';

import Link from 'next/link';

export default function GlobalError({
  reset,
}: {
  error: Error & { digest?: string };
  reset: () => void;
}) {
  return (
    <main className="poko-system-page">
      <h1 className="poko-system-title">Something went wrong</h1>
      <p className="poko-system-desc">
        An unexpected error occurred while loading this page. Try again or return home.
      </p>
      <div className="poko-system-actions">
        <button type="button" onClick={reset} className="poko-btn poko-btn-blue">
          Try Again
        </button>
        <Link href="/home" className="poko-btn poko-btn-ghost">
          Back to Home
        </Link>
      </div>
    </main>
  );
}
