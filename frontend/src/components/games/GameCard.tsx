import Link from 'next/link';
import type { GameEntry } from '@/lib/data/catalog';
import { GameArtwork } from './GameArtwork';
import { LikeBadge } from './LikeBadge';

// Styling migrated to Tailwind utilities (OD-1 PR1). The .game-tile* classes
// remain in globals.css only for the profile page's hand-rolled tile until
// the page migration (PR4) replaces it.
export function GameCard({ game }: { game: GameEntry }) {
  return (
    <Link
      href={`/games/${game.word}`}
      className="group flex min-w-0 flex-col gap-2"
      aria-label={`Open ${game.title}`}
    >
      <div className="relative aspect-video w-full overflow-hidden rounded-md bg-surface transition-[transform,filter] duration-[180ms] ease-[ease] group-hover:brightness-[1.06]">
        <GameArtwork
          word={game.word}
          // block! preserves the pre-migration cascade: the old
          // .game-tile-thumb .game-artwork rule (0,2,0) out-specificked
          // .game-artwork-fallback's display:grid, so tiles rendered it as
          // block. Plain utilities would lose to the unlayered fallback rule.
          className="block! h-full w-full object-cover transition-transform duration-[240ms] ease-[ease] group-hover:scale-[1.03]"
        />
        <div className="absolute bottom-2 left-2 z-[2]">
          <LikeBadge word={game.word} likePct={game.likePct} />
        </div>
      </div>
      <div className="m-0 overflow-hidden text-ellipsis whitespace-nowrap text-[0.9375rem] font-bold leading-[1.25] text-text">
        {game.title}
      </div>
      <div className="flex items-center gap-2 overflow-hidden text-ellipsis whitespace-nowrap text-[0.78rem] text-text-muted">
        <span>By {game.creator}</span>
        <span>·</span>
        <span>Up to {game.cap}</span>
      </div>
    </Link>
  );
}
