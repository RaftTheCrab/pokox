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
 * OD-4 P3 D3: the simulated feed is gone. This reducer applies a CHAT event
 * relayed by the host (the wire never carries a client-chosen author - the
 * host attributes the sender's uid). `myUid` is the uid the host returned
 * from this client's own SIGNIN (u-... style, minted server-side), so own
 * messages render as You and everything else as the raw uid.
 */
export function applyRemote(
  messages: ChatMessage[],
  uid: string,
  text: string,
  myUid: string,
): ChatMessage[] {
  const trimmed = text.trim();
  if (trimmed.length === 0) return messages;
  if (trimmed.length > 256) return messages; // the host refuses >256 before relay
  const author = uid === myUid ? 'You' : uid;
  return [...messages, { id: nextId(), author, text: trimmed, at: 'now' }];
}

/**
 * A local, host-unattributed line: connection notices and send refusals.
 * Real messages always go through applyRemote so authorship stays the
 * host's word, never the browser's.
 */
export function applyNotice(messages: ChatMessage[], text: string): ChatMessage[] {
  return [...messages, { id: nextId(), author: 'system', text, at: '' }];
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
