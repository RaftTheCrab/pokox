'use client';

import Link from 'next/link';
import { useRef } from 'react';
import { GameCard } from '@/components/games/GameCard';
import type { GameEntry } from '@/lib/data/catalog';

export function GameCarousel({
  title,
  games,
  seeAllHref,
}: {
  title: string;
  games: readonly GameEntry[];
  seeAllHref?: string;
}) {
  const scroller = useRef<HTMLDivElement>(null);

  if (games.length === 0) {
    return null;
  }

  const scroll = (direction: number) => {
    scroller.current?.scrollBy({ left: direction * 540, behavior: 'smooth' });
  };

  return (
    <section className="carousel-section" aria-label={title}>
      <div className="carousel-header">
        <h2>{title}</h2>
        <div style={{ display: 'flex', alignItems: 'center', gap: '0.65rem' }}>
          {seeAllHref && (
            <Link href={seeAllHref} className="poko-section-link">
              See all
            </Link>
          )}
          <div className="carousel-arrows">
            <button
              type="button"
              className="carousel-arrow"
              aria-label={`Scroll ${title} left`}
              onClick={() => scroll(-1)}
            >
              <svg width={15} height={15} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
                <path d="m15 18-6-6 6-6" />
              </svg>
            </button>
            <button
              type="button"
              className="carousel-arrow"
              aria-label={`Scroll ${title} right`}
              onClick={() => scroll(1)}
            >
              <svg width={15} height={15} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
                <path d="m9 18 6-6-6-6" />
              </svg>
            </button>
          </div>
        </div>
      </div>
      <div className="carousel-scroller" ref={scroller}>
        {games.map((game) => (
          <GameCard key={game.word} game={game} />
        ))}
      </div>
    </section>
  );
}
