import { NextResponse } from 'next/server';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import { searchGames } from '@/lib/data/catalog';

export async function GET(req: Request) {
  const { searchParams } = new URL(req.url);
  const q = searchParams.get('q') ?? '';
  const games = await fetchCatalogGames();
  return NextResponse.json({ games: searchGames(games, q) });
}
