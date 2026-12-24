// Server-only catalog read (OD-3 D1-portal): the portal renders from the
// control-plane registry's GET /v1/catalog — one source of truth, no
// portal-local fixture. A failure renders the honest empty state; it never
// falls back to fake games.
import { controlPlaneBaseUrl, webControlPlaneHeaders } from '@/lib/games/ticket';
import { catalogRowToGameEntry, isCatalogRow, type GameEntry } from '@/lib/data/catalog';

const CATALOG_REVALIDATE_SECONDS = 60;

function catalogRowsFrom(payload: unknown): unknown[] {
  if (typeof payload !== 'object' || payload === null) return [];
  const games = (payload as { games?: unknown }).games;
  return Array.isArray(games) ? games : [];
}

/**
 * Fetches and maps the live catalog. Public read, cached server-side for a
 * minute; every failure mode (unconfigured base URL, HTTP error, malformed
 * body, network error) resolves to an empty list.
 */
export async function fetchCatalogGames(
  env: Record<string, string | undefined> = process.env,
): Promise<GameEntry[]> {
  const baseUrl = controlPlaneBaseUrl(env);
  if (!baseUrl) return [];

  try {
    const res = await fetch(`${baseUrl}/v1/catalog`, {
      headers: webControlPlaneHeaders(env),
      next: { revalidate: CATALOG_REVALIDATE_SECONDS },
    });
    if (!res.ok) {
      console.error(`[catalog] GET /v1/catalog failed with HTTP ${res.status}`);
      return [];
    }
    const rows = catalogRowsFrom(await res.json());
    return rows.filter(isCatalogRow)
      .map(catalogRowToGameEntry)
      .filter((game) => game.word.length > 0);
  } catch (error) {
    console.error('[catalog] GET /v1/catalog failed:', error);
    return [];
  }
}
