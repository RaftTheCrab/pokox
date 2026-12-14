'use client';

import { useEffect, useState } from 'react';
import { GameCarousel } from '@/components/games/GameCarousel';
import { buildCarouselRows, readRecentWords } from '@/lib/carousels';
import { CATALOG_GAMES } from '@/lib/data/catalog';

/**
 * OD-1 D2: "Continue" row fed by local recent-visit state. Renders nothing
 * until there are recents (the catalog fixture carries no live play data).
 */
export function ContinueCarousel() {
  const [rows, setRows] = useState<ReturnType<typeof buildCarouselRows>>([]);

  useEffect(() => {
    setRows(buildCarouselRows(CATALOG_GAMES, readRecentWords()));
  }, []);

  return (
    <>
      {rows.map((row) => (
        <GameCarousel key={row.title} title={row.title} games={row.games} />
      ))}
    </>
  );
}
