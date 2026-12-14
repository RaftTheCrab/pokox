'use client';

import Link from 'next/link';
import { useRouter } from 'next/navigation';
import { useEffect, useState } from 'react';
import { PokoAvatarPreview } from '@/components/portal/PokoAvatarPreview';

export default function ProfilePage() {
  const router = useRouter();
  const [username, setUsername] = useState<string | null>(null);
  const [colors, setColors] = useState({
    head: '#facc15',
    torso: '#3b82f6',
    arms: '#facc15',
    legs: '#1f2937',
  });
  const [equippedIds, setEquippedIds] = useState<string[]>([]);
  const [loading, setLoading] = useState(true);

  useEffect(() => {
    Promise.all([
      fetch('/api/auth/session', { cache: 'no-store' }).then((r) => r.json()),
      fetch('/api/player/avatar', { cache: 'no-store' }).then((r) => r.json()),
      fetch('/api/player/inventory', { cache: 'no-store' }).then((r) => r.json()),
    ])
      .then(([sessionData, avatarData, invData]) => {
        setUsername(sessionData.authenticated && sessionData.user ? sessionData.user.username : null);
        if (avatarData.colors) setColors(avatarData.colors);
        if (Array.isArray(invData.equippedIds)) setEquippedIds(invData.equippedIds);
      })
      .finally(() => setLoading(false));
  }, []);

  async function handleSignOut() {
    await fetch('/api/auth/logout', { method: 'POST' });
    window.dispatchEvent(new Event('pokox-state-changed'));
    router.push('/login');
    router.refresh();
  }

  return (
    <main style={{ maxWidth: 960, margin: '1.75rem auto', padding: '0 1.25rem' }}>
      <section className="poko-card" style={{ padding: '1.5rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', flexWrap: 'wrap', gap: '1.25rem' }}>
        <div style={{ display: 'flex', alignItems: 'center', gap: '1.25rem' }}>
          <div style={{ width: 96, background: 'var(--poko-surface-elevated)', border: '1px solid var(--poko-border)', borderRadius: 10, padding: '0.25rem' }}>
            <PokoAvatarPreview
              size={96}
              mode="2D"
              headColor={colors.head}
              torsoColor={colors.torso}
              armsColor={colors.arms}
              legsColor={colors.legs}
              equippedIds={equippedIds}
            />
          </div>
          <div>
            <h1 style={{ margin: 0, fontSize: '1.4rem', fontWeight: 800 }}>
              {loading ? 'Loading…' : username ?? 'Not Signed In'}
            </h1>
            <p style={{ margin: '0.35rem 0 0', color: 'var(--poko-text-muted)', fontSize: '0.875rem' }}>
              13+ Account · Manage your avatar, Pokoins, devices, and creations.
            </p>
          </div>
        </div>

        <div style={{ display: 'flex', gap: '0.6rem', flexWrap: 'wrap' }}>
          <Link href="/avatar" className="poko-btn poko-btn-blue">
            Edit Avatar
          </Link>
          <Link href="/app/settings" className="poko-btn poko-btn-ghost">
            Settings
          </Link>
          {username ? (
            <button type="button" onClick={handleSignOut} className="poko-btn poko-btn-ghost">
              Sign Out
            </button>
          ) : (
            <Link href="/login" className="poko-btn poko-btn-green">
              Sign In
            </Link>
          )}
        </div>
      </section>
    </main>
  );
}
