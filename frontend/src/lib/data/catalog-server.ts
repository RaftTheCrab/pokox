// Server-only catalog read (OD-3 D1-portal): the portal renders from the
// control-plane registry's GET /v1/catalog — one source of truth, no
// portal-local fixture. A failure renders the honest empty state; it never
// falls back to fake games.
import { controlPlaneBaseUrl, webControlPlaneHeaders } from '@/lib/games/ticket';
import { catalogRowToGameEntry, isCatalogRow, type GameEntry } from '@/lib/data/catalog';
import { resolveCreatorDisplayNames } from '@/lib/server/creator-names';
import { readLikePcts, readRecentLikeCounts } from '@/lib/server/feedback-store';
import { buildUpAndComingRow } from '@/lib/carousels';

const CATALOG_REVALIDATE_SECONDS = 60;

function catalogRowsFrom(payload: unknown): unknown[] {
  if (typeof payload !== 'object' || payload === null) return [];
  const games = (payload as { games?: unknown }).games;
  return Array.isArray(games) ? games : [];
}

/**
 * Distinguishes the two honest empty-looking states a home render can face:
 * a control plane that answered with zero games, and one that could not be
 * reached (or could not be asked — unconfigured URL, HTTP error, malformed
 * body, network failure). The portal cannot tell those failure modes apart,
 * so they share one bucket, but they must never masquerade as 'ok, empty' —
 * that is what made the old home copy lie about reachability.
 */
export type CatalogState =
  | { kind: 'ok'; games: GameEntry[] }
  | { kind: 'unreachable' };

/**
 * Fetches and maps the live catalog, reporting whether the control plane
 * actually answered. Public read, cached server-side for a minute; no
 * failure mode ever fabricates games.
 */
export async function fetchCatalogState(
  env: Record<string, string | undefined> = process.env,
): Promise<CatalogState> {
  const baseUrl = controlPlaneBaseUrl(env);
  if (!baseUrl) return { kind: 'unreachable' };

  try {
    const res = await fetch(`${baseUrl}/v1/catalog`, {
      headers: webControlPlaneHeaders(env),
      next: { revalidate: CATALOG_REVALIDATE_SECONDS },
    });
    if (!res.ok) {
      console.error(`[catalog] GET /v1/catalog failed with HTTP ${res.status}`);
      return { kind: 'unreachable' };
    }
    const rows = catalogRowsFrom(await res.json()).filter(isCatalogRow);
    const creatorNames = await resolveCreatorDisplayNames(
      rows.flatMap((row) => (typeof row.developer_id === 'string' ? [row.developer_id] : [])),
      env,
    );
    const games = await attachLikePcts(
      rows
        .map((row) => catalogRowToGameEntry(row, creatorNames))
        .filter((game) => game.word.length > 0),
    );
    return { kind: 'ok', games };
  } catch (error) {
    console.error('[catalog] GET /v1/catalog failed:', error);
    return { kind: 'unreachable' };
  }
}

/**
 * Plain game list for callers that do not care why a catalog is empty.
 * A reachable-but-empty catalog and a failure both yield [] — surfaces that
 * must tell the two apart should call fetchCatalogState instead.
 */
export async function fetchCatalogGames(
  env: Record<string, string | undefined> = process.env,
): Promise<GameEntry[]> {
  const state = await fetchCatalogState(env);
  return state.kind === 'ok' ? state.games : [];
}

/**
 * OD-1 D1 — overlays the portal's real like-% aggregate onto the mapped
 * entries. The registry catalog has no rating data; votes live in the portal
 * Postgres (portal.game_feedback), so the join happens here. On any store
 * failure the catalog still renders — honestly badge-less, never with a
 * fabricated percentage.
 */
async function attachLikePcts(games: GameEntry[]): Promise<GameEntry[]> {
  if (games.length === 0) return games;
  try {
    const likePcts = await readLikePcts(games.map((game) => game.word));
    return games.map((game) => ({ ...game, likePct: likePcts.get(game.word) ?? null }));
  } catch (error) {
    console.error('[catalog] like aggregates unavailable:', error);
    return games;
  }
}

/**
 * OD-1 D6 — the home page's "Up-and-Coming" row: games ranked by recent like
 * velocity (a real aggregate over portal.game_feedback), deliberately
 * different from the catalog-order "Recommended For You" grid. Empty when no
 * game has recent likes — an absent carousel, never a fabricated ranking —
 * and empty on any store failure, the same honest degrade as the badges.
 */
export async function fetchUpAndComingGames(games: GameEntry[]): Promise<readonly GameEntry[]> {
  if (games.length === 0) return [];
  try {
    const recentLikeCounts = await readRecentLikeCounts(games.map((game) => game.word));
    return buildUpAndComingRow(games, recentLikeCounts)?.games ?? [];
  } catch (error) {
    console.error('[catalog] up-and-coming ordering unavailable:', error);
    return [];
  }
}
