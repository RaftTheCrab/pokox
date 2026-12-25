import type { Metadata } from 'next';
import Link from 'next/link';

export const metadata: Metadata = {
  title: 'Updating',
  description: 'PokoX is currently updating.',
};

export default function MaintenancePage() {
  return (
    <main className="poko-system-page poko-animate-in">
      <img
        src="/images/branding/pokox-logo.svg"
        alt="PokoX"
        width={44}
        height={44}
        style={{ display: 'block', marginBottom: '0.25rem' }}
      />
      <h1 className="poko-system-title">PokoX is updating</h1>
      <p className="poko-system-desc">
        We are rolling out updates right now. Check status or try again in a few minutes.
      </p>
      <div className="poko-system-actions">
        <Link href="/status" className="poko-btn poko-btn-blue">
          View Status
        </Link>
        <Link href="/home" className="poko-btn poko-btn-ghost">
          Try Home
        </Link>
      </div>
    </main>
  );
}
