import type { Metadata } from 'next';
import Link from 'next/link';
import { AchievementIcon, UserBadgeIcon, type UserBadge } from '@/components/ui/BadgeIcon';

export const metadata: Metadata = {
  title: 'Badges & Achievements',
};

const OFFICIAL_BADGES: ReadonlyArray<{
  id: UserBadge;
  name: string;
  colorLabel: string;
  howToEarn: string;
  description: string;
}> = [
  {
    id: 'verified',
    name: 'Verified',
    colorLabel: 'Royal Blue',
    howToEarn: 'Assigned to officially verified PokoX accounts.',
    description: 'Confirms authenticity for notable creators, partners, and official accounts.',
  },
  {
    id: 'admin',
    name: 'Administrator',
    colorLabel: 'Crimson Shield',
    howToEarn: 'Official PokoX staff and platform administrators only.',
    description: 'Identifies platform staff responsible for safety, moderation, and operations.',
  },
  {
    id: 'developer',
    name: 'Developer',
    colorLabel: 'Emerald Hex',
    howToEarn: 'Reach 500+ total visits across your published experiences (or verified developer list).',
    description: 'Recognizes creators building live experiences on PokoX.',
  },
  {
    id: 'creator',
    name: 'Content Creator',
    colorLabel: 'Violet Star',
    howToEarn: 'Accepted into the official private Creators community (invite-only with admin verification).',
    description: 'Awarded to approved video makers, streamers, and community creators.',
  },
];

const MILESTONES: ReadonlyArray<{
  id: string;
  name: string;
  threshold: string;
  description: string;
}> = [
  {
    id: 'visits-10',
    name: 'First Spark',
    threshold: '10 total visits',
    description: 'Your published experiences reached their first 10 visits.',
  },
  {
    id: 'visits-50',
    name: 'Rising Builder',
    threshold: '50 total visits',
    description: 'Reach 50 total visits across your experiences.',
  },
  {
    id: 'visits-100',
    name: 'Crowd Pleaser',
    threshold: '100 total visits',
    description: 'Reach 100 total visits on PokoX.',
  },
  {
    id: 'visits-250',
    name: 'World Shaper',
    threshold: '250 total visits',
    description: 'Reach 250 total visits across your experiences.',
  },
  {
    id: 'visits-500',
    name: 'Grand Architect',
    threshold: '500 total visits',
    description: 'Reach 500 total visits. Unlocks the Developer badge.',
  },
];

export default function BadgesDocsPage() {
  return (
    <main className="poko-page-narrow" style={{ display: 'flex', flexDirection: 'column', gap: '1.75rem' }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <div>
          <Link href="/docs" style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)', textDecoration: 'none' }}>
            ← Documentation
          </Link>
          <h1 className="poko-page-title" style={{ marginTop: 4 }}>Badges &amp; Achievements</h1>
          <p className="poko-page-subtitle">
            Official role badges displayed beside usernames and collectible milestone achievements.
          </p>
        </div>
        <Link href="/inventory?category=badges" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
          View My Achievements
        </Link>
      </div>

      {/* Overview */}
      <section style={{ borderRadius: 8, background: 'var(--poko-surface)', border: '1px solid var(--poko-border-muted)', padding: '1.15rem 1.35rem' }}>
        <p style={{ margin: 0, fontSize: '0.875rem', color: 'var(--poko-text-muted)', lineHeight: 1.5 }}>
          Only the four official role badges show next to usernames. Milestone achievements show as medallions on your
          Profile and Inventory.
        </p>
      </section>

      {/* Official Badges */}
      <section aria-label="Official badges" style={{ display: 'flex', flexDirection: 'column', gap: '0.85rem' }}>
        <div>
          <h2 style={{ margin: 0, fontSize: '1.2rem', fontWeight: 800 }}>Official Role Badges</h2>
          <p style={{ margin: '0.2rem 0 0', fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            Evaluated server-side. Users cannot self-grant official badges.
          </p>
        </div>

        <div style={{ display: 'grid', gridTemplateColumns: 'repeat(auto-fill, minmax(260px, 1fr))', gap: '0.85rem' }}>
          {OFFICIAL_BADGES.map((badge) => (
            <article
              key={badge.id}
              style={{
                borderRadius: 8,
                background: 'var(--poko-surface)',
                padding: '1.15rem 1.25rem',
                display: 'flex',
                flexDirection: 'column',
                gap: '0.75rem',
              }}
            >
              <div style={{ display: 'flex', alignItems: 'center', gap: '0.85rem' }}>
                <AchievementIcon id={badge.id} size={56} earned />
                <div style={{ minWidth: 0 }}>
                  <div style={{ display: 'flex', alignItems: 'center', gap: 6, fontWeight: 800, fontSize: '0.98rem' }}>
                    <span>{badge.name}</span>
                    <UserBadgeIcon badge={badge.id} size={16} />
                  </div>
                  <div style={{ fontSize: '0.74rem', color: 'var(--poko-text-dim)', marginTop: 2 }}>
                    {badge.colorLabel} · Shown inline
                  </div>
                </div>
              </div>
              <p style={{ margin: 0, fontSize: '0.82rem', color: 'var(--poko-text-muted)', lineHeight: 1.45 }}>
                {badge.description}
              </p>
              <div
                style={{
                  marginTop: 'auto',
                  paddingTop: '0.6rem',
                  borderTop: '1px solid var(--poko-border-muted)',
                  fontSize: '0.78rem',
                  color: 'var(--poko-text)',
                }}
              >
                <strong>How to earn:</strong> <span style={{ color: 'var(--poko-text-muted)' }}>{badge.howToEarn}</span>
              </div>
            </article>
          ))}
        </div>
      </section>

      {/* Visit Milestones */}
      <section aria-label="Milestone achievements" style={{ display: 'flex', flexDirection: 'column', gap: '0.85rem' }}>
        <div>
          <h2 style={{ margin: 0, fontSize: '1.2rem', fontWeight: 800 }}>Experience Visit Milestones</h2>
          <p style={{ margin: '0.2rem 0 0', fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            Earned automatically as your published experiences accumulate visits. Shown as profile medallions only.
          </p>
        </div>

        <div style={{ borderRadius: 8, background: 'var(--poko-surface)', overflow: 'hidden' }}>
          {MILESTONES.map((m) => (
            <div key={m.id} className="settings-row" style={{ gap: '1rem' }}>
              <div style={{ display: 'flex', alignItems: 'center', gap: '0.9rem', minWidth: 0 }}>
                <AchievementIcon id={m.id} size={52} earned />
                <div style={{ minWidth: 0 }}>
                  <div className="settings-row-label" style={{ fontSize: '0.92rem' }}>{m.name}</div>
                  <div className="settings-row-value">{m.description}</div>
                </div>
              </div>
              <span
                style={{
                  padding: '0.22rem 0.6rem',
                  borderRadius: 999,
                  background: 'var(--poko-btn-secondary)',
                  color: 'var(--poko-text)',
                  fontSize: '0.74rem',
                  fontWeight: 600,
                  whiteSpace: 'nowrap',
                  flexShrink: 0,
                }}
              >
                {m.threshold}
              </span>
            </div>
          ))}
        </div>
      </section>
    </main>
  );
}
