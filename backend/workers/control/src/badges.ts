// Canonical control-plane badge allowlists & evaluation rules.
// Kept private on the server; clients cannot self-grant Verified or Admin.

export const CREATORS_GROUP_ID = 'grp_8cc939e7';

export const PRIVATE_VERIFIED_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);
export const PRIVATE_ADMIN_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);
export const PRIVATE_DEVELOPER_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);
export const PRIVATE_CREATOR_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);

export type OfficialBadgeId = 'verified' | 'admin' | 'developer' | 'creator';

export function resolveOfficialBadges(input: {
  username: string;
  isInCreatorsGroup: boolean;
  totalGameVisits: number;
}): OfficialBadgeId[] {
  const key = input.username.trim().toLowerCase();
  const out: OfficialBadgeId[] = [];
  if (PRIVATE_VERIFIED_USERS.has(key)) out.push('verified');
  if (PRIVATE_ADMIN_USERS.has(key)) out.push('admin');
  if (PRIVATE_DEVELOPER_USERS.has(key) || input.totalGameVisits >= 500) out.push('developer');
  if (PRIVATE_CREATOR_USERS.has(key) || input.isInCreatorsGroup) out.push('creator');
  return out;
}
