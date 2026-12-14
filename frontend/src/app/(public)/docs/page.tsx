import Link from 'next/link';
import { loadGuideDocs } from '@/lib/docs/guide-loader';
import { MarkdownView } from '@/lib/markdown/MarkdownView';

export default async function DocsPage({
  searchParams,
}: {
  searchParams: Promise<{ topic?: string }>;
}) {
  const { topic = 'faq' } = await searchParams;
  const docs = loadGuideDocs();
  const activeDoc = docs.find((d) => d.id === topic) ?? docs[0];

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
          DOCUMENTATION
        </div>
        <nav style={{ display: 'flex', flexDirection: 'column', gap: '0.25rem' }}>
          {docs.map((doc) => {
            const active = doc.id === activeDoc.id;
            return (
              <Link
                key={doc.id}
                href={`/docs?topic=${doc.id}`}
                style={{
                  padding: '0.45rem 0.6rem',
                  borderRadius: 'var(--poko-radius-sm)',
                  fontSize: '0.8125rem',
                  fontWeight: active ? 700 : 500,
                  background: active ? 'var(--poko-surface-elevated)' : 'transparent',
                  color: active ? 'var(--poko-text)' : 'var(--poko-text-muted)',
                }}
              >
                {doc.title}
              </Link>
            );
          })}
        </nav>
      </aside>

      <article className="poko-card" style={{ padding: '1.5rem 1.75rem' }}>
        <MarkdownView content={activeDoc.content} />
      </article>
    </main>
  );
}
