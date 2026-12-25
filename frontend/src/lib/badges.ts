// Official PokoX badge & achievement definitions (server-evaluated).
import type { UserBadge } from '@/components/ui/BadgeIcon';

export const CREATORS_GROUP_ID = 'grp_8cc939e7';

// Private platform allowlists (stored lowercase for case-insensitive matching).
export const PRIVATE_VERIFIED_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);
export const PRIVATE_ADMIN_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);
export const PRIVATE_DEVELOPER_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);
export const PRIVATE_CREATOR_USERS = new Set<string>(['galvion.ai', 'raftthecrab']);

export interface AchievementBadge {
  id: string;
  name: string;
  description: string;
  kind: 'role' | 'milestone';
  icon: UserBadge | 'milestone';
  threshold?: number;
  earned: boolean;
}

const ROLE_BADGES: ReadonlyArray<{
  id: UserBadge;
  name: string;
  description: string;
}> = [
  {
    id: 'verified',
    name: 'Verified',
    description: 'Awarded to officially verified PokoX accounts.',
  },
  {
    id: 'admin',
    name: 'Administrator',
    description: 'Official PokoX staff member and platform administrator.',
  },
  {
    id: 'developer',
    name: 'Developer',
    description: 'Awarded to creators whose experiences reach 500+ total visits.',
  },
  {
    id: 'creator',
    name: 'Content Creator',
    description: 'Awarded to approved members of the official Creators community.',
  },
];

const VISIT_MILESTONES: ReadonlyArray<{
  id: string;
  threshold: number;
  name: string;
  description: string;
}> = [
  {
    id: 'visits-10',
    threshold: 10,
    name: 'First Spark',
    description: 'Your experiences reached 10 total visits.',
  },
  {
    id: 'visits-50',
    threshold: 50,
    name: 'Rising Builder',
    description: 'Your experiences reached 50 total visits.',
  },
  {
    id: 'visits-100',
    threshold: 100,
    name: 'Crowd Pleaser',
    description: 'Your experiences reached 100 total visits.',
  },
  {
    id: 'visits-250',
    threshold: 250,
    name: 'World Shaper',
    description: 'Your experiences reached 250 total visits.',
  },
  {
    id: 'visits-500',
    threshold: 500,
    name: 'Grand Architect',
    description: 'Your experiences reached 500 total visits and unlocked the Developer badge.',
  },
];

export function evaluateUserBadges(input: {
  username: string;
  isInCreatorsGroup: boolean;
  totalGameVisits: number;
}): {
  primaryBadges: UserBadge[];
  achievements: AchievementBadge[];
} {
  const key = input.username.trim().toLowerCase();
  const isVerified = PRIVATE_VERIFIED_USERS.has(key);
  const isAdmin = PRIVATE_ADMIN_USERS.has(key);
  const isDeveloper = PRIVATE_DEVELOPER_USERS.has(key) || input.totalGameVisits >= 500;
  const isCreator = PRIVATE_CREATOR_USERS.has(key) || input.isInCreatorsGroup;

  const earnedRoleMap: Record<UserBadge, boolean> = {
    verified: isVerified,
    admin: isAdmin,
    developer: isDeveloper,
    creator: isCreator,
  };

  const primaryBadges = ROLE_BADGES.filter((b) => earnedRoleMap[b.id]).map((b) => b.id);

  const achievements: AchievementBadge[] = [
    ...ROLE_BADGES.map((b) => ({
      id: b.id,
      name: b.name,
      description: b.description,
      kind: 'role' as const,
      icon: b.id,
      earned: earnedRoleMap[b.id],
    })),
    ...VISIT_MILESTONES.map((m) => ({
      id: m.id,
      name: m.name,
      description: m.description,
      kind: 'milestone' as const,
      icon: 'milestone' as const,
      threshold: m.threshold,
      earned: input.totalGameVisits >= m.threshold || isDeveloper,
    })),
  ];

  return { primaryBadges, achievements };
}
