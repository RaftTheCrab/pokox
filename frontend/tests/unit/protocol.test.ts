import { describe, expect, it } from 'vitest';
import { buildPokoJoinUri, buildPokoPlayUri, isValidGameWord } from '@/lib/launcher/protocol';

describe('pokox:// launcher protocol', () => {
  it('accepts valid 3-24 character words', () => {
    expect(isValidGameWord('bakery')).toBe(true);
    expect(isValidGameWord('SecretV1?')).toBe(true);
    expect(buildPokoPlayUri('bakery')).toBe('pokox://play/bakery');
  });

  it('rejects invalid words and unsafe characters', () => {
    expect(isValidGameWord('ab')).toBe(false);
    expect(isValidGameWord('a'.repeat(25))).toBe(false);
    expect(isValidGameWord('bad/path')).toBe(false);
    expect(() => buildPokoPlayUri('bad/path')).toThrow();
  });

  it('builds valid invite URIs and rejects invalid invite codes', () => {
    expect(buildPokoJoinUri('room_42')).toBe('pokox://join/room_42');
    expect(() => buildPokoJoinUri('x')).toThrow();
  });
});
