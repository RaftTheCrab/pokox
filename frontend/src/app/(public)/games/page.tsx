import type { Metadata } from 'next';
import Link from 'next/link';
import { GameCard } from '@/components/games/GameCard';
import { Icon } from '@/components/ui/Icon';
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
  title: 'Games — PokoX',
  description: 'Browse small multiplayer experiences from PokoX and independent creators.',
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
  const activeCategory = CATALOG_CATEGORIES.find((option) => option.value === category);
  const filtered = category !== 'all';

  return (
    <main className="discovery-page catalog-page">
      <div className="page-heading">
        <div>
          <p className="eyebrow">The catalog · {games.length} early experiences</p>
          <h1>Find something small to love.</h1>
        </div>
        <Link href="/download" className="poko-btn poko-btn-ghost">
          <Icon name="download" width="16" height="16" /> Get PokoX
        </Link>
      </div>

      <form role="search" action="/games" method="get" className="catalog-toolbar">
        <div className="catalog-search">
          <Icon name="search" width="17" height="17" />
          <label className="sr-only" htmlFor="catalog-q">
            Search experiences
          </label>
          <input
            id="catalog-q"
            type="search"
            name="q"
            defaultValue={q}
            placeholder="Search by name, genre or creator"
            autoComplete="off"
          />
          {category !== 'all' && <input type="hidden" name="category" value={category} />}
          {sort !== 'featured' && <input type="hidden" name="sort" value={sort} />}
          <button type="submit" aria-label="Search experiences">
            <Icon name="arrow" width="17" height="17" />
          </button>
        </div>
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
      </form>

      <div className="catalog-subline">
        <p className="catalog-count" aria-live="polite">
          {resultLabel}
          {q ? ` for “${q}”` : ''}
        </p>
        <nav className="sort-links" aria-label="Sort experiences">
          <span>Sort</span>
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
      </div>

      {emptyCatalog ? (
        <section className="catalog-empty" aria-labelledby="catalog-empty-title">
          <h2 id="catalog-empty-title">The catalog isn&apos;t reachable right now.</h2>
          <p>
            The PokoX game catalog service didn&apos;t respond, so there is nothing to browse yet.
            Nothing here is placeholder data — try again soon.
          </p>
        </section>
      ) : result.length === 0 ? (
        <section className="catalog-empty" aria-labelledby="catalog-empty-title">
          <h2 id="catalog-empty-title">
            {filtered ? 'Nothing in this corner yet.' : 'No worlds by that name — yet.'}
          </h2>
          <p>
            Nothing matched {q ? `“${q}”` : 'this view'}
            {filtered ? ` in ${activeCategory?.label ?? 'this category'}` : ''}. Try a shorter
            search{filtered ? ' or search the whole catalog.' : ' or browse the full catalog.'}
          </p>
          <Link
            href={filtered ? catalogHref({ q, category: 'all', sort }) : catalogHref({ sort })}
            className="poko-btn poko-btn-cream"
          >
            {filtered ? 'Search all experiences' : 'Browse all experiences'}{' '}
            <Icon name="arrow" width="16" height="16" />
          </Link>
        </section>
      ) : (
        <div className="game-grid">
          {result.map((game) => (
            <GameCard key={game.word} game={game} />
          ))}
        </div>
      )}
    </main>
  );
}
