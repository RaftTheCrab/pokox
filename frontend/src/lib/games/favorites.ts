const KEY = 'pokox_favorites';

export interface StorageLike {
  getItem(key: string): string | null;
  setItem(key: string, value: string): void;
}

function defaultStorage(): StorageLike | null {
  try {
    return typeof window !== 'undefined' ? window.localStorage : null;
  } catch {
    return null;
  }
}

/** OD-2 D3: device-local favorites. Client-side by design until accounts persist server-side. */
export function readFavoriteWords(storage: StorageLike | null = defaultStorage()): string[] {
  if (!storage) return [];
  try {
    const parsed: unknown = JSON.parse(storage.getItem(KEY) ?? '[]');
    return Array.isArray(parsed) ? parsed.filter((w): w is string => typeof w === 'string') : [];
  } catch {
    return [];
  }
}

export function isFavorite(word: string, storage?: StorageLike | null): boolean {
  return readFavoriteWords(storage ?? defaultStorage()).includes(word);
}

export function toggleFavoriteWord(word: string, storage: StorageLike | null = defaultStorage()): boolean {
  const current = readFavoriteWords(storage);
  const next = current.includes(word) ? current.filter((w) => w !== word) : [...current, word];
  try {
    storage?.setItem(KEY, JSON.stringify(next));
  } catch {
    // ignore
  }
  return next.includes(word);
}
