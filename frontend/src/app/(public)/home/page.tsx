import type { Metadata } from 'next';
import Link from 'next/link';
import { GameCard } from '@/components/games/GameCard';
import { ContinueCarousel } from '@/components/games/ContinueCarousel';
import { FriendsRow } from '@/components/social/FriendsRow';
import { CATALOG_CATEGORIES } from '@/lib/data/catalog';
import { fetchCatalogGames } from '@/lib/data/catalog-server';

export const metadata: Metadata = {
  title: 'Home',
};

const GENRES = CATALOG_CATEGORIES.filter((c) => c.value !== 'all');

export default async function HomePage() {
  const games = await fetchCatalogGames();
  const nonEmptyCategories = GENRES.map((category) => ({
    ...category,
    items: games.filter((game) => game.category === category.value),
  })).filter((category) => category.items.length > 0);

  return (
    <main className="poko-page poko-home" style={{ display: 'flex', flexDirection: 'column', gap: '1.75rem' }}>
      <div className="poko-page-header" style={{ marginBottom: 0 }}>
        <h1 className="poko-page-title">Home</h1>
      </div>

      <FriendsRow />

      {games.length === 0 ? (
        <section aria-label="Discover">
          <div className="poko-section-head">
            <h2>Recommended For You</h2>
            <Link href="/games" className="poko-section-link">
              See all
            </Link>
          </div>

          <div
            style={{
              display: 'flex',
              flexWrap: 'wrap',
              gap: '0.45rem',
              marginBottom: '1rem',
            }}
          >
            <Link
              href="/games"
              style={{
                display: 'inline-flex',
                alignItems: 'center',
                height: 30,
                padding: '0 0.8rem',
                borderRadius: 999,
                background: 'var(--poko-surface-elevated)',
                border: '1px solid var(--poko-border)',
                color: 'var(--poko-text)',
                fontSize: '0.78rem',
                fontWeight: 600,
                textDecoration: 'none',
              }}
            >
              All
            </Link>
            {GENRES.map((g) => (
              <Link
                key={g.value}
                href={`/games?category=${g.value}`}
                style={{
                  display: 'inline-flex',
                  alignItems: 'center',
                  height: 30,
                  padding: '0 0.8rem',
                  borderRadius: 999,
                  background: 'var(--poko-surface)',
                  border: '1px solid var(--poko-border-muted)',
                  color: 'var(--poko-text-muted)',
                  fontSize: '0.78rem',
                  fontWeight: 600,
                  textDecoration: 'none',
                }}
              >
                {g.label}
              </Link>
            ))}
          </div>

          <div
            className="poko-card"
            style={{
              borderRadius: 14,
              padding: '2.75rem 1.5rem',
              display: 'flex',
              flexDirection: 'column',
              alignItems: 'center',
              textAlign: 'center',
              gap: '0.5rem',
            }}
          >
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
                <rect x="2" y="6" width="20" height="12" rx="3" />
                <path d="M6 12h4" />
                <path d="M8 10v4" />
                <circle cx="15" cy="11" r="1" />
                <circle cx="17.5" cy="13" r="1" />
              </svg>
            </div>
            <h3 style={{ margin: 0, fontSize: '1.02rem', fontWeight: 700 }}>No games yet</h3>
            <p style={{ margin: 0, fontSize: '0.84rem', color: 'var(--poko-text-muted)' }}>
              Games will appear here as soon as they&apos;re published.
            </p>
            <Link href="/app/studio" className="poko-btn poko-btn-ghost" style={{ height: 34, marginTop: '0.4rem' }}>
              Creator Hub
            </Link>
          </div>
        </section>
      ) : (
        <>
          <section aria-label="Recommended For You">
            <div className="poko-section-head">
              <h2>Recommended For You</h2>
              <Link href="/games" className="poko-section-link">
                See all
              </Link>
            </div>
            <div className="poko-game-grid cols-6">
              {games.map((game) => (
                <GameCard key={game.word} game={game} />
              ))}
            </div>
          </section>

          <ContinueCarousel games={games} />

          {nonEmptyCategories.map((category) => (
            <section key={category.value} aria-label={category.label}>
              <div className="poko-section-head">
                <h2>{category.label}</h2>
                <Link href={`/games?category=${category.value}`} className="poko-section-link">
                  See all
                </Link>
              </div>
              <div className="poko-game-grid cols-6">
                {category.items.map((game) => (
                  <GameCard key={game.word} game={game} />
                ))}
              </div>
            </section>
          ))}
        </>
      )}
    </main>
  );
}
