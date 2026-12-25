export interface OfficialSocial {
  id: 'discord' | 'github' | 'tiktok';
  label: string;
  href: string;
}

export const OFFICIAL_SOCIALS: readonly OfficialSocial[] = [
  {
    id: 'discord',
    label: 'Discord',
    href: 'https://discord.gg/tt4gyQJh74',
  },
  {
    id: 'github',
    label: 'GitHub',
    href: 'https://github.com/RaftTheCrab/pokox/',
  },
  {
    id: 'tiktok',
    label: 'TikTok',
    href: 'https://www.tiktok.com/@pokox_?_r=1&_t=ZS-9CQjyvnBlTk',
  },
] as const;
