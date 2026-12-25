// OD-1 D3 — Navbar header-cluster component tests (jsdom). The session and
// notifications fetches are stubbed at the network boundary; the assertions
// are the spec's: signed-in shows the bell with an unread badge and the live
// Pokoins counter; signed-out shows "Pokoins —" (never a fabricated 0) and no
// bell.
// @vitest-environment jsdom
import { afterEach, beforeEach, describe, expect, it, vi } from 'vitest';
import { cleanup, render, screen, waitFor } from '@testing-library/react';
import { Navbar } from '@/components/layout/Navbar';

// next/navigation: the component reads the pathname and a router for logout.
const push = vi.fn();
vi.mock('next/navigation', () => ({
  usePathname: () => pathnameValue,
  useRouter: () => ({ push }),
}));

let pathnameValue = '/home';

type SessionResponse = {
  authenticated: boolean;
  user: { username: string } | null;
  balance?: number;
  avatarColors?: { head: string; torso: string };
};
type NotificationsResponse = {
  authenticated: boolean;
  notifications?: { id: string; type: string; payload: Record<string, string>; createdAt: string }[];
  unread?: number;
};

let sessionResponse: SessionResponse;
let notificationsResponse: NotificationsResponse;

function stubFetch(): ReturnType<typeof vi.fn> {
  const fake = vi.fn((input: RequestInfo | URL) => {
    const url = String(input);
    if (url.includes('/api/auth/session')) {
      return Promise.resolve({ json: () => Promise.resolve(sessionResponse) });
    }
    if (url.includes('/api/player/notifications')) {
      return Promise.resolve({ json: () => Promise.resolve(notificationsResponse) });
    }
    return Promise.reject(new Error(`unexpected fetch in test: ${url}`));
  });
  vi.stubGlobal('fetch', fake);
  return fake;
}

beforeEach(() => {
  pathnameValue = '/home';
  sessionResponse = { authenticated: false, user: null };
  notificationsResponse = { authenticated: false, notifications: [], unread: 0 };
});

afterEach(() => {
  cleanup();
  vi.unstubAllGlobals();
  vi.clearAllMocks();
});

describe('Navbar header cluster (OD-1 D3)', () => {
  it('signed out: renders "Pokoins —", never "Pokoins 0", and no bell', async () => {
    stubFetch();
    render(<Navbar />);
    await waitFor(() => expect(screen.getByTitle('Sign in to see your Pokoins')).toBeTruthy());
    const chip = screen.getByTitle('Sign in to see your Pokoins');
    // The chip carries the Pokoin image (alt "Pokoins") and the dash span —
    // the spec's "Pokoins —" reads through alt + text together.
    expect(screen.getByAltText('Pokoins')).toBeTruthy();
    expect(chip.textContent).toContain('—');
    expect(chip.textContent).not.toContain('0');
    expect(screen.queryByTitle('Notifications')).toBeNull();
    expect(screen.getByText('Sign In')).toBeTruthy();
  });

  it('signed in: shows the bell with an unread-count badge and the live Pokoins counter', async () => {
    sessionResponse = {
      authenticated: true,
      user: { username: 'amy' },
      balance: 175,
      avatarColors: { head: '#facc15', torso: '#3b82f6' },
    };
    notificationsResponse = { authenticated: true, unread: 3, notifications: [] };
    stubFetch();
    render(<Navbar />);
    await waitFor(() => expect(screen.getByTitle('Notifications')).toBeTruthy());
    // The unread count rides its own fetch — wait for the badge state to
    // land rather than asserting the render the bell first appears in.
    await waitFor(() => expect(screen.getByTitle('Notifications').getAttribute('aria-label')).toContain('3 unread'));
    const bell = screen.getByTitle('Notifications');
    expect(bell.getAttribute('aria-label')).toContain('3 unread');
    expect(bell.textContent).toContain('3');
    await waitFor(() => expect(screen.getByTitle('Pokoins Balance')).toBeTruthy());
    expect(screen.getByTitle('Pokoins Balance').textContent).toContain('175');
    expect(screen.getByText('amy')).toBeTruthy();
  });

  it('signed in with zero unread: the bell renders, the badge does not', async () => {
    sessionResponse = {
      authenticated: true,
      user: { username: 'amy' },
      balance: 0,
      avatarColors: { head: '#facc15', torso: '#3b82f6' },
    };
    notificationsResponse = { authenticated: true, unread: 0, notifications: [] };
    stubFetch();
    render(<Navbar />);
    await waitFor(() => expect(screen.getByTitle('Notifications')).toBeTruthy());
    const bell = screen.getByTitle('Notifications');
    expect(bell.getAttribute('aria-label')).toBe('Notifications');
    expect(bell.textContent).not.toMatch(/^\d/);
    // A signed-in zero balance is a real empty wallet — the counter shows 0.
    await waitFor(() => expect(screen.getByTitle('Pokoins Balance')).toBeTruthy());
    expect(screen.getByTitle('Pokoins Balance').textContent).toContain('0');
  });

  it('signed in: opening the bell loads real events and marks them read', async () => {
    sessionResponse = {
      authenticated: true,
      user: { username: 'amy' },
      balance: 10,
      avatarColors: { head: '#facc15', torso: '#3b82f6' },
    };
    notificationsResponse = {
      authenticated: true,
      unread: 1,
      notifications: [
        { id: '7', type: 'friend', payload: { actor: 'Ben' }, createdAt: '2026-12-24T00:00:00.000Z' },
      ],
    };
    const fake = stubFetch();
    render(<Navbar />);
    await waitFor(() => expect(screen.getByTitle('Notifications')).toBeTruthy());
    (screen.getByTitle('Notifications') as HTMLElement).click();
    await waitFor(() => expect(screen.getByText('Ben added you as a friend.')).toBeTruthy());
    const markRead = fake.mock.calls.filter(([, init]) => (init as RequestInit | undefined)?.method === 'POST');
    expect(markRead.length).toBeGreaterThan(0);
    await waitFor(() => expect(screen.getByTitle('Notifications').textContent).not.toContain('1'));
  });
});
