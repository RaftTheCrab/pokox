export interface ChatMessage {
  id: string;
  author: string;
  text: string;
  at: string;
}

let counter = 0;

function nextId(): string {
  counter += 1;
  return `m${Date.now().toString(36)}-${counter}`;
}

/**
 * OD-1 D3: seed messages for the simulated chat feed. The catalog carries
 * no live player data (playing: null), so presence ships simulated until a
 * real chat channel exists behind the data-source seam.
 */
export function seedMessages(gameTitle: string): ChatMessage[] {
  return [
    {
      id: nextId(),
      author: 'system',
      text: 'Chat is simulated for now — live presence is not wired up yet.',
      at: '',
    },
    { id: nextId(), author: 'PokoBuilder', text: `Anyone tried ${gameTitle} co-op yet?`, at: '2m' },
    { id: nextId(), author: 'MuteDev', text: 'The bakery rush route is pure chaos, love it.', at: '1m' },
  ];
}

/** Appends a sent message; returns the array unchanged for empty/whitespace text. */
export function applySend(messages: ChatMessage[], text: string): ChatMessage[] {
  const trimmed = text.trim();
  if (trimmed.length === 0) return messages;
  if (trimmed.length > 500) {
    return [...messages, { id: nextId(), author: 'You', text: `${trimmed.slice(0, 497)}…`, at: 'now' }];
  }
  return [...messages, { id: nextId(), author: 'You', text: trimmed, at: 'now' }];
}

/** Records a played game word for the home page's Continue carousel. */
export function recordRecentGame(word: string): void {
  try {
    const raw = window.localStorage.getItem('pokox_recent_games');
    const parsed: unknown = raw ? JSON.parse(raw) : [];
    const prev = Array.isArray(parsed) ? parsed.filter((w): w is string => typeof w === 'string') : [];
    const next = [word, ...prev.filter((w) => w !== word)].slice(0, 10);
    window.localStorage.setItem('pokox_recent_games', JSON.stringify(next));
  } catch {
    // storage unavailable — recents are a nicety, not a requirement
  }
}
