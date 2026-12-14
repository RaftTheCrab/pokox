const WORD_PATTERN = /^[\p{L}\p{N}!?\-_]{3,24}$/u;

export function isValidGameWord(word: string): boolean {
  return WORD_PATTERN.test(word);
}

/**
 * Builds a safe pokox:// deep-link URI.
 * Never include auth tokens, session secrets, or user PII in protocol URLs.
 */
export function buildPokoPlayUri(word: string): string {
  if (!isValidGameWord(word)) {
    throw new Error(`Invalid PokoX game word: "${word}"`);
  }
  return `pokox://play/${encodeURIComponent(word)}`;
}

export function buildPokoJoinUri(inviteCode: string): string {
  const cleaned = inviteCode.trim();
  if (!/^[A-Za-z0-9_-]{4,32}$/.test(cleaned)) {
    throw new Error('Invalid invite code format');
  }
  return `pokox://join/${encodeURIComponent(cleaned)}`;
}
