// Shared shell nav data (OD-1 PR3). The four primary links render in the
// desktop top bar (Navbar) and as the drawer's secondary group (SidebarNav);
// one definition keeps the two surfaces from drifting.

export const TOP_NAV_ITEMS: ReadonlyArray<{ href: string; label: string }> = [
  { href: '/games', label: 'Discover' },
  { href: '/store', label: 'Marketplace' },
  { href: '/app/studio', label: 'Create' },
  { href: '/app/wallet', label: 'Pokoins' },
];
