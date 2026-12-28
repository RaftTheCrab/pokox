// OD-1 PR3 — shell drawer behavior (jsdom). Navbar (hamburger trigger) and
// SidebarNav (drawer) are rendered together over the shared drawer store; the
// assertions are the spec's a11y floor: dialog semantics, focus moving into
// the drawer on open and back to the trigger on close, Escape to dismiss, and
// the Tab trap cycling inside the drawer.
// @vitest-environment jsdom
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { cleanup, fireEvent, render, screen, within } from '@testing-library/react';
import { Navbar } from '@/components/layout/Navbar';
import { SidebarNav } from '@/components/layout/SidebarNav';
import { setDrawerOpen } from '@/lib/shell/drawer';

vi.mock('next/navigation', () => ({
  usePathname: () => '/home',
  useRouter: () => ({ push: vi.fn() }),
}));

// SidebarNav reads the session context; a fixed signed-in shape keeps the
// account-switcher entry realistic without stubbing the provider's fetches.
vi.mock('@/components/auth/SessionProvider', () => ({
  useSession: () => ({
    username: 'amy',
    avatarColors: { head: '#facc15', torso: '#3b82f6', arms: '#facc15', legs: '#1f2937' },
  }),
}));

beforeEach(() => {
  setDrawerOpen(false);
  vi.stubGlobal(
    'fetch',
    vi.fn(() => Promise.reject(new Error('no network in drawer tests'))),
  );
});

afterEach(() => {
  cleanup();
  vi.unstubAllGlobals();
  vi.clearAllMocks();
});

function renderShell() {
  return render(
    <>
      <Navbar />
      <SidebarNav />
    </>,
  );
}

describe('shell navigation drawer (OD-1 PR3)', () => {
  it('opens from the hamburger: dialog semantics, trigger aria-expanded, focus enters the drawer', () => {
    renderShell();
    const trigger = screen.getByRole('button', { name: 'Open navigation menu' });
    expect(trigger.getAttribute('aria-controls')).toBe('poko-nav-drawer');
    expect(trigger.getAttribute('aria-expanded')).toBe('false');

    // Closed drawer is out of the accessibility tree (aria-hidden + visibility).
    expect(screen.queryByRole('dialog', { name: 'Navigation menu' })).toBeNull();

    fireEvent.click(trigger);
    const dialog = screen.getByRole('dialog', { name: 'Navigation menu' });
    expect(dialog.getAttribute('aria-modal')).toBe('true');
    expect(trigger.getAttribute('aria-expanded')).toBe('true');
    expect(document.activeElement).toBe(screen.getByRole('button', { name: 'Close navigation menu' }));
  });

  it('carries the primary and desktop-top nav links plus a search field', () => {
    renderShell();
    fireEvent.click(screen.getByRole('button', { name: 'Open navigation menu' }));
    const dialog = screen.getByRole('dialog', { name: 'Navigation menu' });
    for (const label of ['Home', 'Profile', 'Messages', 'Friends', 'Avatar', 'Inventory', 'Communities']) {
      // Scoped to the dialog: the hidden desktop sidebar carries the same
      // labels, and only the drawer's links should satisfy this contract.
      expect(within(dialog).getByRole('link', { name: label })).toBeTruthy();
    }
    for (const label of ['Discover', 'Marketplace', 'Create', 'Pokoins']) {
      expect(within(dialog).getByRole('link', { name: label })).toBeTruthy();
    }
    // The strip the drawer replaces exposed Discover/Store on mobile; the
    // drawer must keep that reach via its own search form and top-nav group.
    expect(within(dialog).getByRole('searchbox', { name: 'Search PokoX' })).toBeTruthy();
  });

  it('Escape closes the drawer and returns focus to the hamburger trigger', () => {
    renderShell();
    const trigger = screen.getByRole('button', { name: 'Open navigation menu' });
    // jsdom does not focus the clicked button; a real browser does. Focus it
    // explicitly so the restore-on-close has a real trigger to return to.
    trigger.focus();
    fireEvent.click(trigger);
    expect(screen.getByRole('dialog', { name: 'Navigation menu' })).toBeTruthy();

    fireEvent.keyDown(document, { key: 'Escape' });
    expect(screen.queryByRole('dialog', { name: 'Navigation menu' })).toBeNull();
    expect(trigger.getAttribute('aria-expanded')).toBe('false');
    expect(document.activeElement).toBe(trigger);
  });

  it('scrim click closes the drawer', () => {
    renderShell();
    fireEvent.click(screen.getByRole('button', { name: 'Open navigation menu' }));
    const scrim = document.querySelector('.poko-drawer-scrim');
    expect(scrim).toBeTruthy();
    fireEvent.click(scrim!);
    expect(screen.queryByRole('dialog', { name: 'Navigation menu' })).toBeNull();
  });

  it('Tab cycles inside the drawer: wrapping at the last focusable lands on the close button', () => {
    renderShell();
    fireEvent.click(screen.getByRole('button', { name: 'Open navigation menu' }));
    const dialog = screen.getByRole('dialog', { name: 'Navigation menu' });
    const focusables = dialog.querySelectorAll<HTMLElement>('a[href], button:not([disabled]), input');
    expect(focusables.length).toBeGreaterThan(1);

    const last = focusables[focusables.length - 1];
    last.focus();
    fireEvent.keyDown(dialog, { key: 'Tab' });
    expect(document.activeElement).toBe(focusables[0]);

    fireEvent.keyDown(dialog, { key: 'Tab', shiftKey: true });
    expect(document.activeElement).toBe(last);
  });
});
