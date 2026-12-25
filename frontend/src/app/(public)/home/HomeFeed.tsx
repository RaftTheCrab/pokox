// OD-1 D6 — the home page's presentational body, split from the async data
// loader in page.tsx so the carousel composition is renderable in component
// tests. "Recommended For You" keeps catalog (featured) order; "Up-and-Coming"
// is the like-velocity row and renders nothing when no game has recent likes.
import { GameCard } from '@/components/games/GameCard';
import { Icon } from '@/components/ui/Icon';
import { EmptyState } from '@/components/ui/EmptyState';
import { GameCarousel } from '@/components/games/GameCarousel';
import { ContinueCarousel } from '@/components/games/ContinueCarousel';
import { FriendsRow } from '@/components/social/FriendsRow';
import { CATALOG_CATEGORIES } from '@/lib/data/catalog';
import type { GameEntry } from '@/lib/data/catalog';
import { homeCatalogEmptyState, homeCatalogUnreachableState } from '@/lib/ui/empty-states';
import { UP_AND_COMING_TITLE } from '@/lib/carousels';
import Link from 'next/link';

export function HomeFeed({
  games,
  upAndComing,
  catalogReachable,
}: {
  games: readonly GameEntry[];
  upAndComing: readonly GameEntry[];
  /** False when the control plane could not be read — the copy must not claim an empty catalog then. */
  catalogReachable: boolean;
}) {
  const catalogEmpty = games.length === 0;
  const populatedCategories = CATALOG_CATEGORIES.filter((category) => category.value !== 'all')
    .map((category) => ({
      category,
      items: games.filter((game) => game.category === category.value),
    }))
    .filter((group) => group.items.length > 0);

  return (
    <main className="poko-page poko-home">
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Home</h1>
      </div>

      <FriendsRow games={games} />
      <GameCarousel title="Recommended For You" games={games} seeAllHref="/games" />
      <GameCarousel title={UP_AND_COMING_TITLE} games={upAndComing} />
      <ContinueCarousel games={games} />

      {catalogEmpty ? (
        <EmptyState
          icon={<Icon name="games" width="28" height="28" />}
          {...(catalogReachable ? homeCatalogEmptyState() : homeCatalogUnreachableState())}
        />
      ) : (
        <section className="category-grid-section" aria-label="Browse by category">
          {populatedCategories.map(({ category, items }) => (
            <div key={category.value} className="category-block">
              <div className="poko-section-head" style={{ marginBottom: 0 }}>
                <h2>{category.label}</h2>
                <Link href={`/games?category=${category.value}`} className="poko-section-link">
                  See all
                </Link>
              </div>
              <div className="poko-game-grid cols-6">
                {items.map((game) => (
                  <GameCard key={game.word} game={game} />
                ))}
              </div>
            </div>
          ))}
        </section>
      )}
    </main>
  );
}
