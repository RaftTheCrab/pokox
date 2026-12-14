'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';

const CATEGORIES = ['Account Information', 'Privacy', 'Appearance', 'Connected Accounts'] as const;
type Category = (typeof CATEGORIES)[number];

export default function SettingsPage() {
  const [category, setCategory] = useState<Category>('Account Information');
  const [theme, setTheme] = useState<'dark' | 'light'>('dark');
  const [username, setUsername] = useState<string | null>(null);

  useEffect(() => {
    const current = document.documentElement.getAttribute('data-theme');
    if (current === 'light' || current === 'dark') {
      setTheme(current);
    }
    fetch('/api/auth/session', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ authenticated: boolean; user: { username: string } | null }>)
      .then((data) => {
        if (data.authenticated && data.user) setUsername(data.user.username);
      })
      .catch(() => {});
  }, []);

  function updateTheme(next: 'dark' | 'light') {
    setTheme(next);
    document.documentElement.setAttribute('data-theme', next);
    try {
      localStorage.setItem('pokox_theme', next);
    } catch {
      // ignore
    }
  }

  return (
    <main style={{ maxWidth: 960, margin: '1.75rem auto', padding: '0 1.25rem' }}>
      <h1 style={{ margin: '0 0 1.25rem', fontSize: '1.35rem', fontWeight: 800 }}>Settings</h1>

      <div style={{ display: 'flex', gap: '1.4rem', alignItems: 'flex-start', flexWrap: 'wrap' }}>
        <nav aria-label='Settings categories' style={{ width: 210, flexShrink: 0, display: 'flex', flexDirection: 'column', gap: '0.2rem' }}>
          {CATEGORIES.map((c) => (
            <button
              key={c}
              type='button'
              onClick={() => setCategory(c)}
              aria-current={category === c ? 'true' : undefined}
              className={category === c ? 'settings-nav-item active' : 'settings-nav-item'}
            >
              {c}
            </button>
          ))}
        </nav>

        <div style={{ flex: 1, minWidth: 280, display: 'flex', flexDirection: 'column', gap: '1rem' }}>
          {category === 'Account Information' && (
            <section className='poko-card' style={{ padding: '1.25rem', display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Username</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  {username ?? 'Sign in to view your account details.'}
                </div>
              </div>
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Sign-in method</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  Username and password. Connected sign-in providers are not available yet.
                </div>
              </div>
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Session</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  {username
                    ? 'Signed in with a secure HttpOnly session cookie.'
                    : 'Not signed in.'}
                </div>
              </div>
            </section>
          )}

          {category === 'Privacy' && (
            <section className='poko-card' style={{ padding: '1.25rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: '1rem', flexWrap: 'wrap' }}>
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Privacy &amp; Compliance</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  Strictly necessary HttpOnly session cookies only. Review your legal policies anytime.
                </div>
              </div>
              <Link href='/privacy' className='poko-btn poko-btn-ghost'>
                Privacy Policy
              </Link>
            </section>
          )}

          {category === 'Appearance' && (
            <section className='poko-card' style={{ padding: '1.25rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: '1rem', flexWrap: 'wrap' }}>
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Theme</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  Choose Dark or Light mode for PokoX Web.
                </div>
              </div>
              <div style={{ display: 'flex', gap: '0.4rem' }}>
                <button
                  type='button'
                  onClick={() => updateTheme('dark')}
                  className={`poko-btn ${theme === 'dark' ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
                >
                  Dark
                </button>
                <button
                  type='button'
                  onClick={() => updateTheme('light')}
                  className={`poko-btn ${theme === 'light' ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
                >
                  Light
                </button>
              </div>
            </section>
          )}

          {category === 'Connected Accounts' && (
            <section className='poko-card' style={{ padding: '1.25rem', display: 'flex', flexDirection: 'column', gap: '0.9rem' }}>
              <div>
                <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Connected sign-in providers</div>
                <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
                  No external accounts are connected. Provider sign-in (Google and others) is not available yet.
                </div>
              </div>
            </section>
          )}
        </div>
      </div>
    </main>
  );
}
