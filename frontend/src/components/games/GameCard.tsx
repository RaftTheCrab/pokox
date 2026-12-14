import Link from 'next/link';
import type { GameEntry } from '@/lib/data/catalog';
import { GameArtwork } from './GameArtwork';
import { Icon } from '@/components/ui/Icon';

export function GameCard({ game }: { game: GameEntry }) {
  return (
    <Link href={`/games/${game.word}`} className="poko-card game-card" aria-label={`Explore ${game.title}`}>
      <div className="game-card-visual">
        <GameArtwork word={game.word} />
        <span className="art-label">Illustration</span>
        <span className="game-card-open"><Icon name="arrow" /></span>
      </div>
      <div className="game-card-body">
        <div className="game-card-kicker"><span>{game.genre}</span><span>Development preview</span></div>
        <h3>{game.title}</h3>
        <p>{game.description}</p>
        <div className="game-card-meta"><span>By {game.creator}</span><span><Icon name="social" width="15" height="15" /> Up to {game.cap}</span></div>
      </div>
    </Link>
  );
}
