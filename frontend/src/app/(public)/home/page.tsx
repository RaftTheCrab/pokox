import Link from 'next/link';
import { GameCard } from '@/components/games/GameCard';
import { Icon } from '@/components/ui/Icon';
import { CATALOG_GAMES } from '@/lib/data/catalog';

export default function HomePage() {
  return (
    <main className="discovery-page">
      <div className="discovery-layout">
        <section aria-labelledby="discover-title">
          <div className="section-heading"><div><p className="eyebrow">Made for a little exploration</p><h2 id="discover-title">Discover PokoX</h2></div><Link className="text-link" href="/games">Browse all <Icon name="arrow" width="16" height="16" /></Link></div>
          <div className="game-grid">{CATALOG_GAMES.map((game) => <GameCard key={game.word} game={game} />)}</div>
          <p className="catalog-note">An early look at our first two experiences. Live player counts and ratings aren&apos;t connected yet.</p>
        </section>
        <aside className="discovery-aside" aria-label="Getting started">
          <section className="poko-card start-panel">
            <div className="panel-icon"><Icon name="games" width="24" height="24" /></div>
            <h2>Your next adventure<br />starts here.</h2>
            <p>Explore on the web. Play in the PokoX app.</p>
            <ol className="start-steps"><li><span>01</span> Find an experience you like</li><li><span>02</span> Get the app for your device</li><li><span>03</span> Open it with Play in PokoX</li></ol>
            <Link href="/download" className="poko-btn poko-btn-blue">Get the app <Icon name="download" width="16" height="16" /></Link>
            <span className="platform-note">Windows &amp; Android · Check build availability</span>
          </section>
          <Link href="/avatar" className="poko-card aside-link"><Icon name="avatar" /><span><strong>A little more you.</strong><small>Make your avatar your own</small></span><Icon name="arrow" width="16" height="16" /></Link>
        </aside>
      </div>
      <section className="creator-strip" aria-labelledby="creator-title">
        <span className="creator-mark" aria-hidden="true">{'{ }'}</span>
        <div><p className="eyebrow">For the daydreamers and the builders</p><h2 id="creator-title">Got an idea? Give it a world.</h2><p>Get to know Poko Studio and start exploring what you can create.</p></div>
        <Link href="/docs?topic=mute" className="poko-btn poko-btn-ghost">Explore creator docs <Icon name="arrow" width="16" height="16" /></Link>
      </section>
    </main>
  );
}
