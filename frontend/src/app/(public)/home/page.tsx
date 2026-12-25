import type { Metadata } from 'next';
import { fetchCatalogState, fetchUpAndComingGames } from '@/lib/data/catalog-server';
import { HomeFeed } from './HomeFeed';

export const metadata: Metadata = {
  title: 'Home',
};

export default async function HomePage() {
  const state = await fetchCatalogState();
  const games = state.kind === 'ok' ? state.games : [];
  const upAndComing = await fetchUpAndComingGames(games);
  return <HomeFeed games={games} upAndComing={upAndComing} catalogReachable={state.kind === 'ok'} />;
}
