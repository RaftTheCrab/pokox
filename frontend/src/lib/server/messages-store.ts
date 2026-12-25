import { randomUUID } from 'node:crypto';

export interface StoredDirectMessage {
  id: string;
  from: string;
  to: string;
  body: string;
  at: string;
  read: boolean;
}

const MAX_MESSAGES_PER_THREAD = 100;
const MAX_THREADS = 500;
const threads = new Map<string, StoredDirectMessage[]>();

export function threadKeyFor(userA: string, userB: string): string {
  return [userA.trim().toLowerCase(), userB.trim().toLowerCase()].sort().join('::');
}

export function listMessagesForUser(username: string): StoredDirectMessage[] {
  const me = username.trim().toLowerCase();
  const out: StoredDirectMessage[] = [];
  for (const [key, list] of threads.entries()) {
    const [a, b] = key.split('::');
    if (a !== me && b !== me) continue;
    out.push(...list);
  }
  return out.sort((x, y) => x.at.localeCompare(y.at));
}

export function listThreadMessages(userA: string, userB: string): StoredDirectMessage[] {
  return [...(threads.get(threadKeyFor(userA, userB)) ?? [])];
}

export function appendDirectMessage(from: string, to: string, body: string): StoredDirectMessage {
  const key = threadKeyFor(from, to);
  const existing = threads.get(key) ?? [];
  const message: StoredDirectMessage = {
    id: `dm_${randomUUID().slice(0, 8)}`,
    from,
    to,
    body,
    at: new Date().toISOString(),
    read: false,
  };
  const next = [...existing, message].slice(-MAX_MESSAGES_PER_THREAD);
  if (!threads.has(key) && threads.size >= MAX_THREADS) {
    const oldest = threads.keys().next().value;
    if (oldest) threads.delete(oldest);
  }
  threads.set(key, next);
  return message;
}

export function markThreadRead(reader: string, peer: string): number {
  const key = threadKeyFor(reader, peer);
  const existing = threads.get(key);
  if (!existing) return 0;
  const me = reader.trim().toLowerCase();
  let updated = 0;
  for (const msg of existing) {
    if (msg.to.toLowerCase() === me && !msg.read) {
      msg.read = true;
      updated += 1;
    }
  }
  return updated;
}

export function countUnreadForUser(username: string): number {
  const me = username.trim().toLowerCase();
  let count = 0;
  for (const list of threads.values()) {
    for (const msg of list) {
      if (msg.to.toLowerCase() === me && !msg.read) count += 1;
    }
  }
  return count;
}

export function resetMessagesForTests(): void {
  threads.clear();
}
