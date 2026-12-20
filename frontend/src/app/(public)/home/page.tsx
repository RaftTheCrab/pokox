import { GameCard } from '@/components/games/GameCard';
import { Icon } from '@/components/ui/Icon';
import { GameCarousel } from '@/components/games/GameCarousel';
import { ContinueCarousel } from '@/components/games/ContinueCarousel';
import { FriendsRow } from '@/components/social/FriendsRow';
import { CATALOG_CATEGORIES } from '@/lib/data/catalog';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import type { GameEntry } from '@/lib/data/catalog';

export default async function HomePage() {
  const games = await fetchCatalogGames();
  return (
    <main className="discovery-page roblox-home">
      <FriendsRow games={games} />
      <GameCarousel title="Recommended For You" games={games} />
      <ContinueCarousel games={games} />

      <section className="category-grid-section" aria-label="Browse by category">
        {CATALOG_CATEGORIES.filter((category) => category.value !== 'all').map((category) => (
          <div key={category.value} className="category-block">
            <h2>{category.label}</h2>
            <div className="game-grid">
              {games.filter((game) => game.category === category.value).map((game) => (
                <GameCard key={game.word} game={game} />
              ))}
            </div>
          </div>
        ))}
      </section>

      <p className="catalog-note">
        {games.length === 0
          ? 'The PokoX catalog service isn\'t reachable right now — no games to browse, and nothing here is placeholder data.'
          : 'An early look at the first PokoX experiences. Live player counts and ratings aren\'t connected yet.'}
      </p>

      <div className="discovery-layout">
        <aside className="discovery-aside" aria-label="Getting started">
          <section className="poko-card start-panel">
            <div className="panel-icon"><Icon name="games" width="24" height="24" /></div>
            <h2>Your next adventure<br />starts here.</h2>
            <p>Explore on the web. Play in the PokoX app.</p>
            <ol className="start-steps"><li><span>01</span> Find an experience you like</li><li><span>02</span> Get the app for your device</li><li><span>03</span> Open it with Play in PokoX</li></ol>
            <a href="/download" className="poko-btn poko-btn-blue">Get the app <Icon name="download" width="16" height="16" /></a>
            <span className="platform-note">Windows &amp; Android · Check build availability</span>
          </section>
          <a href="/avatar" className="poko-card aside-link"><Icon name="avatar" /><span><strong>A little more you.</strong><small>Make your avatar your own</small></span><Icon name="arrow" width="16" height="16" /></a>
        </aside>
      </div>

      <section className="creator-strip" aria-labelledby="creator-title">
        <span className="creator-mark" aria-hidden="true">{'{ }'}</span>
        <div><p className="eyebrow">For the daydreamers and the builders</p><h2 id="creator-title">Got an idea? Give it a world.</h2><p>Get to know Poko Studio and start exploring what you can create.</p></div>
        <a href="/docs?topic=mute" className="poko-btn poko-btn-cream">Explore creator docs <Icon name="arrow" width="17" height="17" /></a>
      </section>
    </main>
  );
}
