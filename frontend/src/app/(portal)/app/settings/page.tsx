'use client';

import Link from 'next/link';
import { useEffect, useState } from 'react';

export default function SettingsPage() {
  const [theme, setTheme] = useState<'dark' | 'light'>('dark');

  useEffect(() => {
    const current = document.documentElement.getAttribute('data-theme');
    if (current === 'light' || current === 'dark') {
      setTheme(current);
    }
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
    <main style={{ maxWidth: 820, margin: '1.75rem auto', padding: '0 1.25rem' }}>
      <h1 style={{ margin: '0 0 1.25rem', fontSize: '1.35rem', fontWeight: 800 }}>Settings</h1>

      <div style={{ display: 'flex', flexDirection: 'column', gap: '1rem' }}>
        <section className="poko-card" style={{ padding: '1.25rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: '1rem', flexWrap: 'wrap' }}>
          <div>
            <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Appearance</div>
            <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
              Choose Dark or Light mode for PokoX Web.
            </div>
          </div>
          <div style={{ display: 'flex', gap: '0.4rem' }}>
            <button
              type="button"
              onClick={() => updateTheme('dark')}
              className={`poko-btn ${theme === 'dark' ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
            >
              Dark
            </button>
            <button
              type="button"
              onClick={() => updateTheme('light')}
              className={`poko-btn ${theme === 'light' ? 'poko-btn-blue' : 'poko-btn-ghost'}`}
            >
              Light
            </button>
          </div>
        </section>

        <section className="poko-card" style={{ padding: '1.25rem', display: 'flex', justifyContent: 'space-between', alignItems: 'center', gap: '1rem', flexWrap: 'wrap' }}>
          <div>
            <div style={{ fontWeight: 700, fontSize: '0.9375rem' }}>Privacy &amp; Compliance</div>
            <div style={{ fontSize: '0.8125rem', color: 'var(--poko-text-muted)', marginTop: 2 }}>
              Strictly necessary HttpOnly session cookies only. Review your legal policies anytime.
            </div>
          </div>
          <Link href="/privacy" className="poko-btn poko-btn-ghost">
            Privacy Policy
          </Link>
        </section>
      </div>
    </main>
  );
}
