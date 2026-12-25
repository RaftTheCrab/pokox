import { NextResponse } from 'next/server';
import { fetchCatalogGames } from '@/lib/data/catalog-server';
import { clientIpFrom, enforceRateLimit } from '@/lib/security/rate-limit';
import { publicCacheHeaders, TtlCache } from '@/lib/server/bff-cache';

interface SearchResultPayload {
  query: string;
  experiences: Array<{ word: string; title: string; category: string }>;
  scopes: Array<{ label: string; scope?: string; href: string }>;
}

const searchCache = new TtlCache<SearchResultPayload>(250);
const SEARCH_CACHE_TTL_SEC = 30;

export async function GET(req: Request) {
  const limited = enforceRateLimit(req, 'default', clientIpFrom(req));
  if (limited) return limited;

  const { searchParams } = new URL(req.url);
  const rawQuery = (searchParams.get('q') ?? '').trim().slice(0, 64);
  const q = rawQuery.toLowerCase();

  if (!q) {
    return NextResponse.json(
      {
        query: '',
        experiences: [],
        scopes: [
          { label: 'Discover', href: '/games' },
          { label: 'Marketplace', href: '/store' },
          { label: 'Avatar', href: '/avatar' },
          { label: 'Creator Hub', href: '/app/studio' },
          { label: 'Docs', href: '/docs' },
        ],
      },
      { headers: publicCacheHeaders(60, 120) },
    );
  }

  const cached = searchCache.get(q);
  if (cached) {
    return NextResponse.json(cached, {
      headers: {
        ...publicCacheHeaders(SEARCH_CACHE_TTL_SEC, 60),
        'X-Cache': 'HIT',
      },
    });
  }

  let matchedGames: Array<{ word: string; title: string; category: string }> = [];
  try {
    const games = await fetchCatalogGames();
    matchedGames = games
      .filter((g) => g.title.toLowerCase().includes(q) || g.word.toLowerCase().includes(q))
      .slice(0, 5)
      .map((g) => ({ word: g.word, title: g.title, category: g.category }));
  } catch {
    matchedGames = [];
  }

  const payload: SearchResultPayload = {
    query: rawQuery,
    experiences: matchedGames,
    scopes: [
      { label: rawQuery, scope: 'in Experiences', href: `/games?q=${encodeURIComponent(rawQuery)}` },
      { label: rawQuery, scope: 'in Marketplace', href: `/store?q=${encodeURIComponent(rawQuery)}` },
      { label: rawQuery, scope: 'in Creator Store', href: `/app/studio/assets?q=${encodeURIComponent(rawQuery)}` },
      { label: rawQuery, scope: 'in Docs', href: `/docs?topic=faq` },
    ],
  };

  searchCache.set(q, payload, SEARCH_CACHE_TTL_SEC);

  return NextResponse.json(payload, {
    headers: {
      ...publicCacheHeaders(SEARCH_CACHE_TTL_SEC, 60),
      'X-Cache': 'MISS',
    },
  });
}
