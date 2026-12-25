export interface LegalNavItem {
  href: string;
  label: string;
  slug: string;
  exact?: boolean;
}

export interface LegalNavSection {
  title: string;
  items: ReadonlyArray<LegalNavItem>;
}

export function isLegalRoute(pathname: string | null): boolean {
  if (!pathname) return false;
  return (
    pathname === '/legal' ||
    pathname.startsWith('/legal/') ||
    pathname === '/terms' ||
    pathname === '/privacy' ||
    pathname === '/dmca'
  );
}

export const LEGAL_NAV_SECTIONS: ReadonlyArray<LegalNavSection> = [
  {
    title: 'OVERVIEW',
    items: [
      { href: '/legal', label: 'Legal Hub', slug: 'index', exact: true },
    ],
  },
  {
    title: 'CORE POLICIES',
    items: [
      { href: '/terms', label: 'Terms of Service', slug: 'tos' },
      { href: '/privacy', label: 'Privacy Policy', slug: 'privacy' },
      { href: '/dmca', label: 'Copyright & DMCA', slug: 'dmca' },
      { href: '/legal/community-guidelines', label: 'Community Guidelines', slug: 'community-guidelines' },
      { href: '/legal/childrens-privacy', label: "Children's Privacy", slug: 'childrens-privacy' },
      { href: '/legal/eula', label: 'EULA', slug: 'eula' },
    ],
  },
  {
    title: 'PLATFORM & COMMERCE',
    items: [
      { href: '/legal/virtual-currency', label: 'Virtual Currency & Refunds', slug: 'virtual-currency' },
      { href: '/legal/marketplace', label: 'Marketplace & Exchange', slug: 'marketplace' },
      { href: '/legal/developer-agreement', label: 'Developer Agreement', slug: 'developer-agreement' },
    ],
  },
  {
    title: 'GOVERNANCE & DATA',
    items: [
      { href: '/legal/moderator-conduct', label: 'Moderator Conduct', slug: 'moderator-conduct' },
      { href: '/legal/data-map', label: 'Data Map', slug: 'data-map' },
      { href: '/legal/dpia', label: 'DPIA', slug: 'dpia' },
      { href: '/legal/donor-agreement', label: 'Donor Agreement', slug: 'donor-agreement' },
      { href: '/legal/cla', label: 'Contributor CLA', slug: 'cla' },
    ],
  },
];

export const FLAT_LEGAL_NAV: ReadonlyArray<LegalNavItem> = LEGAL_NAV_SECTIONS.flatMap((s) => s.items);
