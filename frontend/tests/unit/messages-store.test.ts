import { beforeEach, describe, expect, it } from 'vitest';
import {
  appendDirectMessage,
  countUnreadForUser,
  listMessagesForUser,
  listThreadMessages,
  markThreadRead,
  resetMessagesForTests,
} from '@/lib/server/messages-store';

describe('messages-store', () => {
  beforeEach(() => {
    resetMessagesForTests();
  });

  it('stores per-thread messages and tracks unread counts', () => {
    appendDirectMessage('amy', 'bob', 'hey bob');
    appendDirectMessage('bob', 'amy', 'hi amy');
    appendDirectMessage('charlie', 'amy', 'yo');

    expect(listThreadMessages('amy', 'bob')).toHaveLength(2);
    expect(listMessagesForUser('amy')).toHaveLength(3);
    expect(countUnreadForUser('amy')).toBe(2);
    expect(countUnreadForUser('bob')).toBe(1);

    const marked = markThreadRead('amy', 'bob');
    expect(marked).toBe(1);
    expect(countUnreadForUser('amy')).toBe(1);
  });
});
