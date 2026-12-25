import { notFound } from 'next/navigation';
import { loadLegalDoc } from '@/lib/legal/docs-loader';
import { LegalAccordion } from '@/components/legal/LegalAccordion';
import { LegalShell } from '@/components/layout/LegalShell';

export function LegalDocView({ slug }: { slug: string }) {
  const doc = loadLegalDoc(slug);
  if (!doc) {
    notFound();
  }

  return (
    <LegalShell activeTitle={doc.meta.title}>
      <div style={{ maxWidth: 920, width: '100%', margin: '0 auto' }}>
        <article className="poko-card poko-doc-article poko-animate-in" style={{ borderRadius: 8 }}>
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
    </LegalShell>
  );
}
