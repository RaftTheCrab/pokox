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
    // Styling migrated to Tailwind utilities (OD-1 PR1); the .carousel-*
    // classes were removed from globals.css.
    <section className="flex flex-col" aria-label={title}>
      <div className="mb-3 flex items-center justify-between gap-3">
        <h2 className="m-0 text-[1.25rem] font-bold tracking-[-0.01em]">{title}</h2>
        <div className="flex items-center gap-[0.65rem]">
          {seeAllHref && (
            <Link href={seeAllHref} className="poko-section-link">
              See all
            </Link>
          )}
          <div className="flex gap-[0.35rem]">
            <button
              type="button"
              className="inline-flex h-[30px] w-[30px] cursor-pointer items-center justify-center rounded-full border border-border bg-surface text-text transition-[border-color,background-color] hover:border-border-hover hover:bg-elevated"
              aria-label={`Scroll ${title} left`}
              onClick={() => scroll(-1)}
            >
              <svg width={15} height={15} viewBox="0 0 24 24" fill="none" stroke="currentColor" strokeWidth={2} strokeLinecap="round" strokeLinejoin="round" aria-hidden="true">
                <path d="m15 18-6-6 6-6" />
              </svg>
            </button>
            <button
              type="button"
              className="inline-flex h-[30px] w-[30px] cursor-pointer items-center justify-center rounded-full border border-border bg-surface text-text transition-[border-color,background-color] hover:border-border-hover hover:bg-elevated"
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
      <div
        className="flex gap-4 overflow-x-auto pb-[0.35rem] [scroll-behavior:smooth] [scrollbar-width:none] [&::-webkit-scrollbar]:hidden"
        ref={scroller}
      >
        {games.map((game) => (
          // Fixed flex basis per card, ported from the old
          // `.carousel-scroller > *` rule (the later clamp() rule won).
          <div key={game.word} className="shrink-0 grow-0 basis-[clamp(220px,22vw,290px)]">
            <GameCard game={game} />
          </div>
        ))}
      </div>
    </section>
  );
}
