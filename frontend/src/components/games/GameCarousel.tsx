'use client';

import { useRef } from 'react';
import { GameCard } from '@/components/games/GameCard';
import type { GameEntry } from '@/lib/data/catalog';

/**
 * OD-1 D2: horizontally scrollable game row with hover arrows.
 * Renders nothing when the row has no games.
 */
export function GameCarousel({ title, games }: { title: string; games: readonly GameEntry[] }) {
  const scroller = useRef<HTMLDivElement>(null);

  if (games.length === 0) {
    return null;
  }

  const scroll = (direction: number) => {
    scroller.current?.scrollBy({ left: direction * 520, behavior: 'smooth' });
  };

  return (
    <section className="carousel-section" aria-label={title}>
      <div className="carousel-header">
        <h2>{title}</h2>
        <div className="carousel-arrows">
          <button type="button" className="carousel-arrow" aria-label={`Scroll ${title} left`} onClick={() => scroll(-1)}>
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2.5" strokeLinecap="round" strokeLinejoin="round">
              <path d="m15 18-6-6 6-6" />
            </svg>
          </button>
          <button type="button" className="carousel-arrow" aria-label={`Scroll ${title} right`} onClick={() => scroll(1)}>
            <svg width="14" height="14" viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth="2.5" strokeLinecap="round" strokeLinejoin="round">
              <path d="m9 18 6-6-6-6" />
            </svg>
          </button>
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
