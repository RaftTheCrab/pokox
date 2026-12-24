'use client';

import { useRef } from 'react';
import { GameCard } from '@/components/games/GameCard';
import type { GameEntry } from '@/lib/data/catalog';

export function GameCarousel({ title, games }: { title: string; games: readonly GameEntry[] }) {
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
        <div className="carousel-arrows">
          <button
            type="button"
            className="carousel-arrow"
            aria-label={`Scroll ${title} left`}
            onClick={() => scroll(-1)}
          >
            <img src="/icons/poko/common/chevron-left.png" alt="" width={14} height={14} className="poko-icon-img" />
          </button>
          <button
            type="button"
            className="carousel-arrow"
            aria-label={`Scroll ${title} right`}
            onClick={() => scroll(1)}
          >
            <img src="/icons/poko/common/chevron-right.png" alt="" width={14} height={14} className="poko-icon-img" />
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
