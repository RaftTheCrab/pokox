import Link from 'next/link';
import { notFound } from 'next/navigation';
import { LEGAL_DOCS, loadLegalDoc } from '@/lib/legal/docs-loader';
import { MarkdownView } from '@/lib/markdown/MarkdownView';

export function LegalDocView({ slug }: { slug: string }) {
  const doc = loadLegalDoc(slug);
  if (!doc) {
    notFound();
  }

  return (
    <main
      className="poko-legal-grid"
      style={{
        maxWidth: 1120,
        margin: '1.75rem auto',
        padding: '0 1.25rem',
      }}
    >
      <aside className="poko-card" style={{ padding: '1rem' }}>
        <div
          style={{
            fontSize: '0.75rem',
            fontWeight: 700,
            color: 'var(--poko-text-muted)',
            marginBottom: '0.6rem',
            letterSpacing: '0.04em',
          }}
        >
          LEGAL &amp; COMPLIANCE
        </div>
        <nav style={{ display: 'flex', flexDirection: 'column', gap: '0.25rem' }}>
          {LEGAL_DOCS.map((item) => {
            const active = item.slug === slug;
            return (
              <Link
                key={item.slug}
                href={`/legal/${item.slug}`}
                style={{
                  padding: '0.4rem 0.6rem',
                  borderRadius: 'var(--poko-radius-sm)',
                  fontSize: '0.8125rem',
                  fontWeight: active ? 700 : 500,
                  background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                  color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                }}
              >
                {item.title}
              </Link>
            );
          })}
        </nav>
      </aside>

      <article className="poko-card" style={{ padding: '1.5rem 1.75rem' }}>
        <div
          role="note"
          style={{
            padding: '0.55rem 0.85rem',
            marginBottom: '1.1rem',
            borderRadius: 8,
            background: 'rgba(234, 179, 8, 0.1)',
            border: '1px solid rgba(234, 179, 8, 0.35)',
            color: 'var(--poko-text-muted)',
            fontSize: '0.75rem',
          }}
        >
          Draft - these policies are maintained by the PokoX team and are pending professional legal review.
        </div>
        <MarkdownView content={doc.content} />
      </article>
    </main>
  );
}
