import Link from 'next/link';
import { GameCard } from '@/components/games/GameCard';
import { GameArtwork } from '@/components/games/GameArtwork';
import { Icon } from '@/components/ui/Icon';
import { CATALOG_GAMES } from '@/lib/data/catalog';

export default function HomePage() {
  return (
    <main className="discovery-page">
      <div className="page-heading">
        <div><p className="eyebrow">A little curiosity goes a long way</p><h1>Find your next playground.</h1></div>
        <Link href="/download" className="poko-btn poko-btn-ghost"><Icon name="download" width="16" height="16" /> Get PokoX</Link>
      </div>
      <section className="discovery-hero" aria-labelledby="featured-title">
        <div className="hero-copy">
          <span className="feature-label"><Icon name="spark" width="15" height="15" /> In the spotlight</span>
          <p className="hero-overline">Good things are better together.</p>
          <h2 id="featured-title">Small bakery.<br />Big possibilities.</h2>
          <p>Roll up your sleeves, bring a friend, and make yourself at home in Poko Bakery.</p>
          <Link href="/games/bakery" className="poko-btn poko-btn-cream">Explore Poko Bakery <Icon name="arrow" width="17" height="17" /></Link>
          <span className="hero-note">Co-op simulation <span aria-hidden="true">/</span> Development preview</span>
        </div>
        <div className="hero-art"><GameArtwork word="bakery" /><span className="art-label">Concept illustration · Not gameplay</span></div>
      </section>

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
