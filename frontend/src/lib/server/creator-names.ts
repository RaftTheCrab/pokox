// D2 — Creator display names. The catalog's developer_id is a registry
// identity; the human-facing name lives in the host-owned
// pokox_accounts.display_name column (identity migration 0001). This lookup
// is read-only by design: the portal's additive-migration rule forbids
// altering host tables, and a SELECT alters nothing.
//
// Degradation is honest and logged: when portal Postgres is unconfigured
// (hermetic local dev) or unreachable, cards fall back to registry creator
// metadata and "Unknown creator" — never a fabricated name.
import { getPool } from './pg';

export async function resolveCreatorDisplayNames(
  developerIds: readonly string[],
  env: Record<string, string | undefined> = process.env,
): Promise<Map<string, string>> {
  if (!env.POKOX_PG_URI) return new Map();
  const ids = [...new Set(developerIds.filter((id) => id.trim().length > 0))];
  if (ids.length === 0) return new Map();
  try {
    const res = await getPool().query<{ user_id: string; display_name: string }>(
      "SELECT user_id, display_name FROM pokox_accounts WHERE user_id = ANY($1::text[]) AND display_name <> ''",
      [ids],
    );
    return new Map(res.rows.map((row) => [row.user_id, row.display_name]));
  } catch (error) {
    console.error('[catalog] creator display-name lookup failed:', error);
    return new Map();
  }
}
