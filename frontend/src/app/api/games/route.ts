import { NextResponse } from 'next/server';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import { searchGames, type GameEntry } from '@/lib/data/catalog';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { publicCacheHeaders, TtlCache } from '@/lib/server/bff-cache';

const gamesCache = new TtlCache<{ games: GameEntry[] }>(150);
const GAMES_TTL_SEC = 30;

export async function GET(req: Request) {
  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const { searchParams } = new URL(req.url);
  const q = (searchParams.get('q') ?? '').trim().slice(0, 64);
  const cacheKey = q.toLowerCase();

  const cached = gamesCache.get(cacheKey);
  if (cached) {
    return NextResponse.json(cached, {
      headers: {
        ...publicCacheHeaders(GAMES_TTL_SEC, 60),
        'X-Cache': 'HIT',
      },
    });
  }

  const games = await fetchCatalogGames();
  const payload = { games: searchGames(games, q) };
  gamesCache.set(cacheKey, payload, GAMES_TTL_SEC);

  return NextResponse.json(payload, {
    headers: {
      ...publicCacheHeaders(GAMES_TTL_SEC, 60),
      'X-Cache': 'MISS',
    },
  });
}
