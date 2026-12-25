import type { Metadata } from 'next';
import Link from 'next/link';
import { GameCard } from '@/components/games/GameCard';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import {
  CATALOG_CATEGORIES,
  normalizeCategory,
  normalizeSort,
  searchGames,
  type CatalogCategory,
  type CatalogSort,
} from '@/lib/data/catalog';

export const metadata: Metadata = {
  title: 'Discover',
  description: 'Browse experiences on PokoX.',
};

function catalogHref(params: { q?: string; category?: CatalogCategory; sort?: CatalogSort }) {
  const sp = new URLSearchParams();
  if (params.q) sp.set('q', params.q);
  if (params.category && params.category !== 'all') sp.set('category', params.category);
  if (params.sort && params.sort !== 'featured') sp.set('sort', params.sort);
  const query = sp.toString();
  return query ? `/games?${query}` : '/games';
}

export default async function GamesCatalogPage({
  searchParams,
}: {
  searchParams: Promise<{ q?: string; category?: string; sort?: string }>;
}) {
  const { q = '', category: rawCategory = 'all', sort: rawSort = 'featured' } = await searchParams;
  const category = normalizeCategory(rawCategory);
  const sort = normalizeSort(rawSort);
  const games = await fetchCatalogGames();
  const result = searchGames(games, q, { category, sort });
  const resultLabel = `${result.length} ${result.length === 1 ? 'experience' : 'experiences'}`;
  const emptyCatalog = games.length === 0;
  const filtered = category !== 'all';

  return (
    <main className="poko-page">
      <div className="poko-page-header">
        <h1 className="poko-page-title">Discover</h1>
      </div>

      <form role="search" action="/games" method="get" className="catalog-toolbar">
        <div style={{ position: 'relative', flex: '1 1 260px', maxWidth: 420 }}>
          <svg
            width={15}
            height={15}
            viewBox="0 0 24 24"
            fill="none"
            stroke="currentColor"
            strokeWidth={2}
            strokeLinecap="round"
            strokeLinejoin="round"
            aria-hidden="true"
            style={{ position: 'absolute', left: 12, top: '50%', transform: 'translateY(-50%)', opacity: 0.55, pointerEvents: 'none' }}
          >
            <circle cx="11" cy="11" r="7" />
            <path d="m20 20-3.5-3.5" />
          </svg>
          <label className="sr-only" htmlFor="catalog-q">
            Filter experiences
          </label>
          <input
            id="catalog-q"
            type="search"
            name="q"
            className="poko-input"
            defaultValue={q}
            placeholder="Filter experiences..."
            autoComplete="off"
            style={{ width: '100%', paddingLeft: 36 }}
          />
          {category !== 'all' && <input type="hidden" name="category" value={category} />}
          {sort !== 'featured' && <input type="hidden" name="sort" value={sort} />}
        </div>

        <nav className="sort-links" aria-label="Sort experiences">
          <span style={{ marginRight: 4 }}>Sort:</span>
          <Link
            href={catalogHref({ q, category, sort: 'featured' })}
            aria-current={sort === 'featured' ? 'page' : undefined}
          >
            Featured
          </Link>
          <Link
            href={catalogHref({ q, category, sort: 'title' })}
            aria-current={sort === 'title' ? 'page' : undefined}
          >
            A–Z
          </Link>
        </nav>
      </form>

      <nav className="filter-chips" aria-label="Filter by category">
        {CATALOG_CATEGORIES.map((option) => (
          <Link
            key={option.value}
            href={catalogHref({ q, category: option.value, sort })}
            className="chip"
            aria-current={category === option.value ? 'page' : undefined}
          >
            {option.label}
          </Link>
        ))}
      </nav>

      <div className="catalog-subline">
        <p className="catalog-count" aria-live="polite">
          {resultLabel}
          {q ? ` for "${q}"` : ''}
        </p>
      </div>

      {emptyCatalog ? (
        <section className="poko-empty-state" aria-labelledby="catalog-empty-title">
          <div
            aria-hidden="true"
            style={{
              width: 44,
              height: 44,
              borderRadius: 12,
              display: 'flex',
              alignItems: 'center',
              justifyContent: 'center',
              background: 'var(--poko-surface-elevated)',
              color: 'var(--poko-text-muted)',
              marginBottom: 4,
            }}
          >
            <svg width={20} height={20} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={1.8} strokeLinecap="round" strokeLinejoin="round">
              <rect x="2" y="6" width="20" height="12" rx="4" />
              <path d="M6 12h4" />
              <path d="M8 10v4" />
              <circle cx="15" cy="11" r="1" fill="currentColor" stroke="none" />
              <circle cx="18" cy="13" r="1" fill="currentColor" stroke="none" />
            </svg>
          </div>
          <h2 id="catalog-empty-title">No experiences yet</h2>
          <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
            Experiences published from Poko Studio will appear here.
          </p>
          <Link href="/app/studio" className="poko-btn poko-btn-ghost" style={{ marginTop: 6 }}>
            Creator Hub
          </Link>
        </section>
      ) : result.length === 0 ? (
        <section className="poko-empty-state" aria-labelledby="catalog-empty-title">
          <h2 id="catalog-empty-title">No matching experiences</h2>
          <p>
            Nothing matched {q ? `"${q}"` : 'this filter'}.
          </p>
          <Link
            href={filtered ? catalogHref({ q, category: 'all', sort }) : catalogHref({ sort })}
            className="poko-btn poko-btn-blue"
            style={{ marginTop: 4 }}
          >
            Show all experiences
          </Link>
        </section>
      ) : (
        <div className="poko-game-grid cols-6">
          {result.map((game) => (
            <GameCard key={game.word} game={game} />
          ))}
        </div>
      )}
    </main>
  );
}
