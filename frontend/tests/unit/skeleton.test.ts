import { readFileSync } from 'node:fs';
import { createElement } from 'react';
import type { ReactElement } from 'react';
import { renderToStaticMarkup } from 'react-dom/server';
import { describe, expect, it } from 'vitest';
import { Skeleton, SkeletonCard } from '@/components/ui/Skeleton';
import GamesLoading from '@/app/(public)/games/loading';
import GameDetailLoading from '@/app/(public)/games/[word]/loading';
import HomeLoading from '@/app/(public)/home/loading';
import StoreLoading from '@/app/(public)/store/loading';
import SocialPage from '@/app/(public)/social/page';
import WalletPage from '@/app/(portal)/app/wallet/page';
import StudioPortalPage from '@/app/(portal)/app/studio/page';

function render(component: ReactElement): string {
  return renderToStaticMarkup(component);
}

function skeletonCount(html: string): number {
  return (html.match(/class="skeleton[ "]/g) ?? []).length;
}

describe('Skeleton component', () => {
  it('renders a line placeholder by default', () => {
    const html = render(createElement(Skeleton, { width: 120 }));
    expect(html).toContain('class="skeleton skeleton-line"');
    expect(html).toContain('width:120px');
  });

  it('adds the short modifier and inline sizing', () => {
    const html = render(createElement(Skeleton, { short: true, width: 72, height: 16, radius: 4 }));
    expect(html).toContain('skeleton-line short');
    expect(html).toContain('width:72px');
    expect(html).toContain('height:16px');
    expect(html).toContain('border-radius:4px');
  });

  it('renders a block variant without the line class', () => {
    const html = render(createElement(Skeleton, { variant: 'block', width: '100%' }));
    expect(html).toContain('class="skeleton"');
    expect(html).not.toContain('skeleton-line');
  });

  it('hides itself from assistive technology', () => {
    const html = render(createElement(Skeleton, {}));
    expect(html).toContain('aria-hidden="true"');
  });

  it('renders a card-shaped placeholder with visual and body lines', () => {
    const html = render(createElement(SkeletonCard, {}));
    expect(html).toContain('skeleton-card');
    expect(html).toContain('skeleton-visual');
    expect(html).toContain('skeleton-body');
    expect(skeletonCount(html)).toBe(4);
  });
});

describe('route loading states', () => {
  it('games loading renders at least one skeleton', () => {
    const html = render(createElement(GamesLoading));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
    expect(html).toContain('aria-busy="true"');
  });

  it('game detail loading renders at least one skeleton', () => {
    const html = render(createElement(GameDetailLoading));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
    expect(html).toContain('aria-busy="true"');
  });

  it('home loading renders at least one skeleton', () => {
    const html = render(createElement(HomeLoading));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
    expect(html).toContain('aria-busy="true"');
  });

  it('store loading renders at least one skeleton', () => {
    const html = render(createElement(StoreLoading));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
    expect(html).toContain('aria-busy="true"');
  });
});

describe('in-page loading states (initial client render)', () => {
  it('social page renders skeletons while friends load', () => {
    const html = render(createElement(SocialPage));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
    expect(html).not.toContain('Loading…');
  });

  it('wallet page renders a skeleton balance and transaction rows while loading', () => {
    const html = render(createElement(WalletPage));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
    expect(html).not.toContain('Loading…');
    expect(html).not.toContain('No transactions yet');
  });

  it('studio page renders skeleton key count while keys load', () => {
    const html = render(createElement(StudioPortalPage));
    expect(skeletonCount(html)).toBeGreaterThanOrEqual(1);
  });
});

describe('skeleton CSS', () => {
  const css = readFileSync(new URL('../../src/styles/globals.css', import.meta.url), 'utf8');

  it('disables the sweep animation under prefers-reduced-motion', () => {
    const block = css.match(/@media \(prefers-reduced-motion: reduce\) \{[\s\S]*?^\}/m);
    expect(block).not.toBeNull();
    const reducedMotion = block?.[0] ?? '';
    expect(reducedMotion).toContain('.skeleton::after');
    expect(reducedMotion).toContain('animation: none');
  });
});
