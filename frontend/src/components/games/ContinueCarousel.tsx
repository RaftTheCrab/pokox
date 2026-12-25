'use client';

import { useEffect, useState } from 'react';
import { GameCarousel } from '@/components/games/GameCarousel';
import { buildCarouselRows, readRecentWords } from '@/lib/carousels';
import type { GameEntry } from '@/lib/data/catalog';

/**
 * OD-1 D2: "Continue" row fed by local recent-visit state. Renders nothing
 * until there are recents (live play data is not connected in P4).
 */
export function ContinueCarousel({ games }: { games: readonly GameEntry[] }) {
  const [rows, setRows] = useState<ReturnType<typeof buildCarouselRows>>([]);

  useEffect(() => {
    setRows(buildCarouselRows(games, readRecentWords()));
  }, [games]);

  return (
    <>
      {rows.map((row) => (
        <GameCarousel key={row.title} title={row.title} games={row.games} />
      ))}
    </>
  );
}
