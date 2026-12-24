import Link from 'next/link';
import type { GameEntry } from '@/lib/data/catalog';
import { GameArtwork } from './GameArtwork';

export function GameCard({ game }: { game: GameEntry }) {
  return (
    <Link href={`/games/${game.word}`} className="game-tile" aria-label={`Open ${game.title}`}>
      <div className="game-tile-thumb">
        <GameArtwork word={game.word} />
      </div>
      <div className="game-tile-title">{game.title}</div>
      <div className="game-tile-meta">
        <span>{game.creator}</span>
        <span>·</span>
        <span>Up to {game.cap}</span>
      </div>
    </Link>
  );
}
