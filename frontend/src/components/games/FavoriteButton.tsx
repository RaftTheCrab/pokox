'use client';

import { useEffect, useState } from 'react';
import { isFavorite, toggleFavoriteWord } from '@/lib/games/favorites';

/** OD-2 D3: device-local favorite toggle. Honest client-side state until accounts persist server-side. */
export function FavoriteButton({ word }: { word: string }) {
  const [fav, setFav] = useState(false);

  useEffect(() => {
    setFav(isFavorite(word));
  }, [word]);

  return (
    <button
      type="button"
      className={fav ? 'poko-btn poko-btn-ghost fav-active' : 'poko-btn poko-btn-ghost'}
      onClick={() => setFav(toggleFavoriteWord(word))}
      aria-pressed={fav}
      title={fav ? 'Remove from favorites' : 'Add to favorites'}
      style={{ height: 44, padding: '0 1rem', borderRadius: 10, gap: '0.4rem', cursor: 'pointer' }}
    >
      <svg
        width="16"
        height="16"
        viewBox="0 0 24 24"
        fill={fav ? 'currentColor' : 'none'}
        stroke="currentColor"
        strokeWidth="2"
        strokeLinecap="round"
        strokeLinejoin="round"
        style={{ display: 'block' }}
      >
        <path d="m12 2 3.09 6.26L22 9.27l-5 4.87 1.18 6.88L12 17.77l-6.18 3.25L7 14.14 2 9.27l6.91-1.01z" />
      </svg>
      {fav ? 'Favorited' : 'Favorite'}
    </button>
  );
}
