import type { Metadata } from 'next';
import Link from 'next/link';
import { notFound } from 'next/navigation';
import { DetailTabs } from '@/components/games/DetailTabs';
import { FavoriteButton } from '@/components/games/FavoriteButton';
import { GameArtwork } from '@/components/games/GameArtwork';
import { GameChatPanel } from '@/components/games/GameChatPanel';
import { LikeBadge } from '@/components/games/LikeBadge';
import { PlayLauncherButton } from '@/components/games/PlayLauncherButton';
import { ReportButton } from '@/components/games/ReportButton';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import { isValidGameWord } from '@/lib/launcher/protocol';

interface GameDetailPageProps {
  params: Promise<{ word: string }>;
}

async function findGame(word: string) {
  if (!isValidGameWord(word)) return null;
  const games = await fetchCatalogGames();
  return games.find((candidate) => candidate.word.toLowerCase() === word.toLowerCase()) ?? null;
}

export async function generateMetadata({ params }: GameDetailPageProps): Promise<Metadata> {
  const { word } = await params;
  const game = await findGame(word);
  if (!game) return { title: 'Experience not found' };
  return { title: game.title, description: game.description };
}

/**
 * OD-1 PR2 — the game-detail page, rebuilt on the PR1 token system. The
 * catalog carries no maturity field, so the hero metadata line shows the
 * game's genre and platform facts — the honest closest data, never a
 * fabricated rating.
 */
export default async function GameDetailPage({ params }: GameDetailPageProps) {
  const { word } = await params;
  const game = await findGame(word);
  if (!game) notFound();

  return (
    <main className="detail-page">
      <nav className="breadcrumb" aria-label="Breadcrumb">
        <Link href="/games">Discover</Link>
        <span aria-hidden="true">/</span>
        <span aria-current="page">{game.title}</span>
      </nav>

      <section className="detail-hero" aria-label={`${game.title} details`}>
        <div className="detail-art">
          <GameArtwork word={game.word} className="h-full w-full" />
        </div>

        <div className="detail-copy">
          <div className="detail-copy-top">
            <h1 className="detail-title">{game.title}</h1>
            <p className="detail-creator">By {game.creator}</p>
            <div className="detail-tags">
              <span className="tag">{game.genre}</span>
              <span className="tag">Up to {game.cap} players</span>
              {game.platforms.map((platform) => (
                <span key={platform} className="tag">
                  {platform}
                </span>
              ))}
              <span className="tag">{game.offlineSupported ? 'Offline supported' : 'Requires connection'}</span>
            </div>
          </div>

          <div className="detail-play-row">
            <PlayLauncherButton word={game.word} valid={isValidGameWord(game.word)} />
            <div className="detail-secondary-actions">
              <LikeBadge word={game.word} likePct={game.likePct} />
              <FavoriteButton word={game.word} />
              <ReportButton word={game.word} title={game.title} />
            </div>
          </div>
        </div>
      </section>

      <div className="poko-two-col mt-6">
        <div className="min-w-0">
          <DetailTabs
            creator={game.creator}
            serverSize={game.cap}
            description={game.description}
            genre={game.genre}
            tags={game.tags}
            platforms={game.platforms}
            offlineSupported={game.offlineSupported}
            serversNote="Servers appear here once players launch this experience."
          />
        </div>
        <aside aria-label={`${game.title} lobby chat`} className="min-w-0">
          <GameChatPanel gameTitle={game.title} gameWord={game.word} />
        </aside>
      </div>
    </main>
  );
}
