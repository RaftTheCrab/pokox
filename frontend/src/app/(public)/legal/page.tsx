import type { Metadata } from 'next';
import Link from 'next/link';
import { LEGAL_DOCS } from '@/lib/legal/docs-loader';
import { LegalShell } from '@/components/layout/LegalShell';

export const metadata: Metadata = {
  title: 'Legal Center',
};

const CORE_POLICIES = [
  {
    href: '/terms',
    title: 'Terms of Service',
    desc: 'Rules governing accounts, experiences, Pokoins, and platform use.',
  },
  {
    href: '/privacy',
    title: 'Privacy Policy',
    desc: 'How PokoX collects, stores, and protects account and gameplay data.',
  },
  {
    href: '/dmca',
    title: 'Copyright & DMCA',
    desc: 'Submit copyright takedown notices or counter-notifications.',
  },
  {
    href: '/legal/community-guidelines',
    title: 'Community Guidelines',
    desc: 'Safety standards, chat moderation, and expected behavior across PokoX.',
  },
];

export default function LegalIndexPage() {
  return (
    <LegalShell activeTitle="Legal Hub">
      <div style={{ maxWidth: 1040, width: '100%', margin: '0 auto', display: 'flex', flexDirection: 'column', gap: '1.5rem' }}>
        <div className="poko-page-header" style={{ marginBottom: 0 }}>
          <div>
            <h1 className="poko-page-title">Legal Center</h1>
            <p className="poko-page-subtitle">
              Policies, terms, privacy notices, and copyright info.
            </p>
          </div>
          <Link href="/app/tickets" className="poko-btn poko-btn-ghost" style={{ height: 34 }}>
            Contact Support
          </Link>
        </div>

        {/* Core policy cards */}
        <section aria-label="Core policies">
          <div
            style={{
              display: 'grid',
              gridTemplateColumns: 'repeat(auto-fill, minmax(230px, 1fr))',
              gap: '0.85rem',
            }}
          >
            {CORE_POLICIES.map((item) => (
              <Link
                key={item.href}
                href={item.href}
                style={{
                  borderRadius: 8,
                  background: 'var(--poko-surface)',
                  border: '1px solid var(--poko-border-muted)',
                  padding: '1.15rem 1.2rem',
                  textDecoration: 'none',
                  color: 'var(--poko-text)',
                  display: 'flex',
                  flexDirection: 'column',
                  gap: '0.35rem',
                }}
              >
                <strong style={{ fontSize: '0.96rem', fontWeight: 700 }}>{item.title}</strong>
                <span style={{ fontSize: '0.8rem', color: 'var(--poko-text-muted)', lineHeight: 1.45 }}>
                  {item.desc}
                </span>
              </Link>
            ))}
          </div>
        </section>

        {/* Full Legal Document Directory */}
        <section aria-label="All legal documents" style={{ display: 'flex', flexDirection: 'column', gap: '0.7rem' }}>
          <h2 style={{ margin: 0, fontSize: '1.05rem', fontWeight: 800 }}>All Policies</h2>
          <div
            style={{
              borderRadius: 8,
              background: 'var(--poko-surface)',
              border: '1px solid var(--poko-border-muted)',
              overflow: 'hidden',
            }}
          >
            {LEGAL_DOCS.map((doc) => (
              <Link
                key={doc.slug}
                href={`/legal/${doc.slug}`}
                className="settings-row"
                style={{ textDecoration: 'none', color: 'var(--poko-text)' }}
              >
                <span className="settings-row-label">{doc.title}</span>
                <span style={{ fontSize: '0.82rem', color: 'var(--poko-text-muted)' }}>Read →</span>
              </Link>
            ))}
          </div>
        </section>
      </div>
    </LegalShell>
  );
}
