'use client';

import Link from 'next/link';
import { useRouter } from 'next/navigation';

export default function NotFound() {
  const router = useRouter();
  return (
    <main className="poko-system-page">
      <div className="poko-system-code" aria-hidden="true">404</div>
      <h1 className="poko-system-title">Page not found</h1>
      <p className="poko-system-desc">
        This page doesn&apos;t exist or has been moved.
      </p>
      <div className="poko-system-actions">
        <button type="button" onClick={() => router.back()} className="poko-btn poko-btn-ghost">
          Go back
        </button>
        <Link href="/home" className="poko-btn poko-btn-blue">
          Back to PokoX
        </Link>
      </div>
    </main>
  );
}
