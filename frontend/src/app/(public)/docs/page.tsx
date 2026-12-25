import type { Metadata } from 'next';
import Link from 'next/link';
import { loadGuideDocs } from '@/lib/docs/guide-loader';
import { MarkdownView } from '@/lib/markdown/MarkdownView';

export const metadata: Metadata = {
  title: 'Documentation',
};

export default async function DocsPage({
  searchParams,
}: {
  searchParams: Promise<{ topic?: string }>;
}) {
  const { topic = 'faq' } = await searchParams;
  const docs = loadGuideDocs();
  const activeDoc = docs.find((d) => d.id === topic) ?? docs[0];

  return (
    <main className="poko-page">
      <div className="poko-page-header">
        <div>
          <h1 className="poko-page-title">Documentation</h1>
          <p className="poko-page-subtitle">Guides for PokoX, Poko Studio, and the Mute language.</p>
        </div>
      </div>

      <div className="poko-legal-grid">
        <nav aria-label="Documentation topics" className="settings-nav poko-legal-nav">
          {docs.map((doc) => {
            const active = doc.id === activeDoc.id;
            return (
              <Link
                key={doc.id}
                href={`/docs?topic=${doc.id}`}
                className={active ? 'settings-nav-item active' : 'settings-nav-item'}
                aria-current={active ? 'page' : undefined}
              >
                {doc.title}
              </Link>
            );
          })}
          <Link href="/docs/badges" className="settings-nav-item">
            Badges &amp; Achievements
          </Link>
        </nav>

        <article className="poko-card poko-doc-article poko-animate-in" style={{ borderRadius: 8 }}>
          <MarkdownView content={activeDoc.content} />
        </article>
      </div>
    </main>
  );
}
