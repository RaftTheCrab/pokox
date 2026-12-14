import { NextResponse } from 'next/server';
import { searchGames } from '@/lib/data/catalog';

export async function GET(req: Request) {
  const { searchParams } = new URL(req.url);
  const q = searchParams.get('q') ?? '';
  return NextResponse.json({ games: searchGames(q) });
}
