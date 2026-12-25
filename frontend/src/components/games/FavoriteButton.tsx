'use client';

import { useEffect, useState } from 'react';
import { isFavorite, toggleFavoriteWord } from '@/lib/games/favorites';

/** Favorite toggle synced with the frontend BFF (/api/player/favorites) with local fallback. */
export function FavoriteButton({ word }: { word: string }) {
  const [fav, setFav] = useState(false);
  const [busy, setBusy] = useState(false);

  useEffect(() => {
    setFav(isFavorite(word));
    fetch('/api/player/favorites', { cache: 'no-store' })
      .then((r) => r.json() as Promise<{ favorites?: string[] }>)
      .then((data) => {
        if (Array.isArray(data.favorites)) {
          setFav(data.favorites.includes(word.trim().toLowerCase()));
        }
      })
      .catch(() => {});
  }, [word]);

  async function handleToggle() {
    if (busy) return;
    const optimistic = toggleFavoriteWord(word);
    setFav(optimistic);
    setBusy(true);
    try {
      const res = await fetch('/api/player/favorites', {
        method: 'POST',
        headers: { 'Content-Type': 'application/json' },
        body: JSON.stringify({ word, action: optimistic ? 'add' : 'remove' }),
      });
      if (res.ok) {
        const data = (await res.json()) as { favorited?: boolean };
        if (typeof data.favorited === 'boolean') {
          setFav(data.favorited);
        }
      }
    } catch {
      // keep local optimistic value
    } finally {
      setBusy(false);
    }
  }

  return (
    <button
      type="button"
      className={fav ? 'poko-btn poko-btn-ghost fav-active' : 'poko-btn poko-btn-ghost'}
      onClick={handleToggle}
      disabled={busy}
      aria-pressed={fav}
      title={fav ? 'Remove from favorites' : 'Add to favorites'}
      style={{ height: 38, padding: '0 0.9rem', borderRadius: 8, gap: '0.45rem', cursor: 'pointer' }}
    >
      <svg
        width={16}
        height={16}
        viewBox="0 0 24 24"
        fill={fav ? 'currentColor' : 'none'}
        stroke="currentColor"
        strokeWidth={1.9}
        strokeLinecap="round"
        strokeLinejoin="round"
        aria-hidden="true"
      >
        <path d="m12 2 3.09 6.26L22 9.27l-5 4.87 1.18 6.88L12 17.77l-6.18 3.25L7 14.14 2 9.27l6.91-1.01L12 2Z" />
      </svg>
      <span>{fav ? 'Favorited' : 'Favorite'}</span>
    </button>
  );
}
