/**
 * Per-surface empty-state copy and CTAs, kept pure so tests assert exactly
 * what each surface renders when its data is empty. Icons stay in the pages.
 */

export interface EmptyStateDescriptor {
  heading: string;
  copy: string;
  cta: { href: string; label: string };
}

export function storeEmptyState(category: string, query: string): EmptyStateDescriptor {
  const qualifier = query ? ` matching “${query}”` : '';
  return {
    heading: `No items in ${category}${qualifier}.`,
    copy: 'Try a different category or search term.',
    cta: { href: '/store', label: 'Browse all items' },
  };
}

export function walletEmptyState(): EmptyStateDescriptor {
  return {
    heading: 'No transactions yet.',
    copy: 'Pokoins you earn or spend will show up here.',
    cta: { href: '/store', label: 'Visit the store' },
  };
}

export function notificationsEmptyState(): EmptyStateDescriptor {
  return {
    heading: 'No new notifications.',
    copy: 'Friend activity and updates will appear here.',
    cta: { href: '/games', label: 'Browse experiences' },
  };
}

export function friendsFilterEmptyState(totalFriends: number, filter: string): EmptyStateDescriptor {
  if (totalFriends === 0) {
    return {
      heading: 'No friends yet.',
      copy: 'Add friends by username to see them here.',
      cta: { href: '/games', label: 'Browse experiences' },
    };
  }
  return {
    heading: `No friends match “${filter}”.`,
    copy: 'Try a different search or clear the filter.',
    cta: { href: '/social', label: 'Clear filter' },
  };
}

/** The home feed when the catalog service answered with zero games. */
export function homeCatalogEmptyState(): EmptyStateDescriptor {
  return {
    heading: 'No games yet.',
    copy: 'Publish an experience in Poko Studio to get started.',
    cta: { href: '/app/studio', label: 'Publish your first game in Studio' },
  };
}

/** The home feed when the catalog could not be read. */
export function homeCatalogUnreachableState(): EmptyStateDescriptor {
  return {
    heading: 'Catalog is temporarily unavailable.',
    copy: 'Unable to load experiences right now. Try again shortly.',
    cta: { href: '/status', label: 'Check service status' },
  };
}
