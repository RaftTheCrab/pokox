import type { Metadata } from 'next';
import Link from 'next/link';
import { GameArtwork } from '@/components/games/GameArtwork';
import { GameCard } from '@/components/games/GameCard';
import { Icon } from '@/components/ui/Icon';
import { PlayLauncherButton } from '@/components/games/PlayLauncherButton';
import { FavoriteButton } from '@/components/games/FavoriteButton';
import { DetailTabs } from '@/components/games/DetailTabs';
import { GameChatPanel } from '@/components/games/GameChatPanel';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import { findGameByWord } from '@/lib/data/catalog';
import { isValidGameWord } from '@/lib/launcher/protocol';

export async function generateMetadata({
  params,
}: {
  params: Promise<{ word: string }>;
}): Promise<Metadata> {
  const { word } = await params;
  const game = findGameByWord(await fetchCatalogGames(), word);
  return {
    title: game ? `${game.title} — PokoX` : `${word} — custom world — PokoX`,
    description: game
      ? game.description
      : `Launch the deterministic ${word} world in PokoX. Up to 20 players per slot on Windows and Android.`,
  };
}

export default async function GameDetailPage({ params }: { params: Promise<{ word: string }> }) {
  const { word } = await params;
  const games = await fetchCatalogGames();
  const game = findGameByWord(games, word);
  const valid = isValidGameWord(word);
  const title = game ? game.title : word;
  const moreGames = games.filter((entry) => entry.word !== game?.word);
  const activePlayers =
    game && game.playing !== null ? `${game.playing} / ${game.cap} per slot` : 'Not live yet';

  return (
    <main className="discovery-page detail-page">
      <nav className="breadcrumb" aria-label="Breadcrumb">
        <Link href="/games">Games</Link>
        <span aria-hidden="true">/</span>
        <span aria-current="page">{title}</span>
      </nav>

      <article className="detail-hero">
        <div className="detail-copy">
          <div className="detail-tags">
            <span className="tag tag-accent">Development preview</span>
            <span className="tag">{game ? game.genre : 'Custom word'}</span>
            <span className="tag">20 players</span>
          </div>
          <h1 className="detail-title">{title}</h1>
          <p className="detail-desc">
            {game
              ? game.description
              : 'A deterministic Mute world launched from your own word. Up to 20 players per slot on Windows and Android.'}
          </p>
          <div className="detail-actions">
            <PlayLauncherButton word={word} valid={valid} />
            <FavoriteButton word={game?.word ?? word} />
          </div>
        </div>
        <div className="detail-art">
          <GameArtwork word={game?.word ?? word} />
          <span className="art-label">
            {game ? 'Original concept artwork' : 'Procedural world'}
          </span>
        </div>
        <GameChatPanel gameTitle={title} gameWord={word} />
      </article>

      <DetailTabs
        description={game ? game.description : 'A deterministic Mute world launched from your own word. Up to 20 players per slot on Windows and Android.'}
        genre={game ? game.genre : 'Custom word'}
        tags={game ? game.tags : []}
        platforms={game ? game.platforms : ['Windows', 'Android']}
        offlineSupported={game ? game.offlineSupported : true}
        serversNote={activePlayers === 'Not live yet' ? 'Multiplayer hosting is not live yet.' : `${activePlayers} across slots.`}
      />

      {moreGames.length > 0 && (
        <section className="detail-more" aria-labelledby="more-games-heading">
          <div className="section-heading">
            <h2 id="more-games-heading">More small worlds</h2>
            <Link href="/games" className="text-link">
              All games <Icon name="arrow" width="15" height="15" />
            </Link>
          </div>
          <div className="game-grid">
            {moreGames.map((entry) => (
              <GameCard key={entry.word} game={entry} />
            ))}
          </div>
        </section>
      )}
    </main>
  );
}
