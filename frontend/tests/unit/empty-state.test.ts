import { createElement, type ReactNode } from 'react';
import { renderToString } from 'react-dom/server';
import { describe, expect, it, vi } from 'vitest';
import { EmptyState } from '@/components/ui/EmptyState';
import {
  friendsFilterEmptyState,
  notificationsEmptyState,
  storeEmptyState,
  walletEmptyState,
} from '@/lib/ui/empty-states';

// next/link needs the App Router context that renderToString does not mount;
// a plain anchor preserves what the tests assert (href + label).
vi.mock('next/link', () => ({
  default: ({ href, children }: { href: string; children: ReactNode }) =>
    createElement('a', { href }, children),
}));

const render = (props: Parameters<typeof EmptyState>[0]) => renderToString(createElement(EmptyState, props));

describe('per-surface empty-state descriptors', () => {
  it('store: names the category, and the query when one is set', () => {
    expect(storeEmptyState('Audio', '')).toMatchObject({
      heading: 'No items in Audio.',
      cta: { href: '/store', label: 'Browse all items' },
    });
    expect(storeEmptyState('All Items', 'hat').heading).toBe('No items in All Items matching “hat”.');
  });

  it('wallet: points the CTA at the store', () => {
    expect(walletEmptyState()).toMatchObject({
      heading: 'No transactions yet.',
      cta: { href: '/store', label: 'Visit the store' },
    });
  });

  it('notifications: points the CTA at the games catalog', () => {
    expect(notificationsEmptyState()).toMatchObject({
      heading: 'No new notifications.',
      cta: { href: '/games', label: 'Browse experiences' },
    });
  });

  it('friends: distinguishes an empty list from a filter miss', () => {
    expect(friendsFilterEmptyState(0, '').heading).toBe('No friends yet.');
    expect(friendsFilterEmptyState(2, 'amy')).toMatchObject({
      heading: 'No friends match “amy”.',
      cta: { href: '/social', label: 'Clear filter' },
    });
  });
});

describe('EmptyState rendering', () => {
  it('renders heading, copy, and a CTA link with the right href', () => {
    const html = render({
      icon: null,
      ...walletEmptyState(),
    });
    expect(html).toContain('No transactions yet.');
    expect(html).toContain('Pokoins you earn or spend will show up here.');
    expect(html).toContain('href="/store"');
    expect(html).toContain('Visit the store');
  });

  it('renders the friends-filter empty state with its CTA href', () => {
    const html = render(friendsFilterEmptyState(0, ''));
    expect(html).toContain('No friends yet.');
    expect(html).toContain('href="/games"');
  });

  it('omits the icon and CTA when they are not provided', () => {
    const html = render({ heading: 'Nothing here.' });
    expect(html).not.toContain('poko-empty-icon');
    expect(html).not.toContain('<a');
    expect(html).toContain('Nothing here.');
  });

  it('applies the panel variant class for small surfaces', () => {
    const html = render({ ...notificationsEmptyState(), variant: 'panel' });
    expect(html).toContain('poko-empty--panel');
  });
});
