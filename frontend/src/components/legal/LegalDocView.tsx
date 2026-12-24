import Link from 'next/link';
import { notFound } from 'next/navigation';
import { LEGAL_DOCS, loadLegalDoc } from '@/lib/legal/docs-loader';
import { LegalAccordion } from '@/components/legal/LegalAccordion';

export function LegalDocView({ slug }: { slug: string }) {
  const doc = loadLegalDoc(slug);
  if (!doc) {
    notFound();
  }

  return (
    <main className="poko-page">
      <div className="poko-page-header">
        <div>
          <h1 className="poko-page-title">{doc.meta.title}</h1>
          <p className="poko-page-subtitle">Legal policies and compliance documentation.</p>
        </div>
      </div>

      <div className="poko-legal-grid">
        <nav aria-label="Legal documents" className="settings-nav poko-legal-nav">
          {LEGAL_DOCS.map((item) => {
            const active = item.slug === slug;
            return (
              <Link
                key={item.slug}
                href={`/legal/${item.slug}`}
                className={active ? 'settings-nav-item active' : 'settings-nav-item'}
                aria-current={active ? 'page' : undefined}
              >
                {item.title}
              </Link>
            );
          })}
        </nav>

        <article className="poko-card poko-doc-article poko-animate-in" style={{ borderRadius: 14 }}>
          <div
            role="note"
            style={{
              padding: '0.6rem 0.9rem',
              marginBottom: '1.35rem',
              borderRadius: 8,
              background: 'var(--poko-surface-elevated)',
              border: '1px solid var(--poko-border)',
              color: 'var(--poko-text-muted)',
              fontSize: '0.8rem',
            }}
          >
            Draft policy pending formal legal review.
          </div>
          <LegalAccordion content={doc.content} />
        </article>
      </div>
    </main>
  );
}
