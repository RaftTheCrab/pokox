const WORD_PATTERN = /^[\p{L}\p{N}!?\-_]{3,24}$/u;

// OD-3 D3: the deep link carries the single-use opaque handle the portal
// minted for this launch (>= 32 bytes of entropy, hex). Still no tokens,
// no session secrets, no PII — the handle alone is worthless without the
// Firebase identity that redeems it.
const HANDLE_PATTERN = /^[0-9a-f]{64}$/i;

export function isValidGameWord(word: string): boolean {
  return WORD_PATTERN.test(word);
}

export function isValidLaunchHandle(handle: string): boolean {
  return HANDLE_PATTERN.test(handle);
}

/**
 * Builds a safe pokox:// deep-link URI for the new Join flow.
 * The handle is required: a link without one cannot name a session, and
 * never include auth tokens, session secrets, or user PII in protocol URLs.
 */
export function buildPokoPlayUri(word: string, handle: string): string {
  if (!isValidGameWord(word)) {
    throw new Error(`Invalid PokoX game word: "${word}"`);
  }
  if (!isValidLaunchHandle(handle)) {
    throw new Error('Invalid launch handle: expected 64 hex characters');
  }
  return `pokox://play/${encodeURIComponent(word)}?handle=${handle.toLowerCase()}`;
}

/**
 * Parses a pokox://play deep link. Returns null for anything the new flow
 * cannot act on — a missing, malformed, or non-hex handle included — so the
 * client never falls back to guessing a game.
 */
export function parsePokoPlayUri(uri: string): { word: string; handle: string } | null {
  let url: URL;
  try {
    url = new URL(uri);
  } catch {
    return null;
  }
  if (url.protocol !== 'pokox:' || url.host !== 'play') return null;
  const word = decodeURIComponent(url.pathname.replace(/^\//, ''));
  const handle = url.searchParams.get('handle') ?? '';
  if (!isValidGameWord(word) || !isValidLaunchHandle(handle)) return null;
  return { word, handle };
}

export function buildPokoJoinUri(inviteCode: string): string {
  const cleaned = inviteCode.trim();
  if (!/^[A-Za-z0-9_-]{4,32}$/.test(cleaned)) {
    throw new Error('Invalid invite code format');
  }
  return `pokox://join/${encodeURIComponent(cleaned)}`;
}
