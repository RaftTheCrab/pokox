import { describe, expect, it } from 'vitest';
import {
  buildPokoJoinUri,
  buildPokoPlayUri,
  isValidGameWord,
  isValidLaunchHandle,
  parsePokoPlayUri,
} from '@/lib/launcher/protocol';

const HANDLE = 'a'.repeat(32) + 'b'.repeat(32); // 64 hex chars (32 bytes)

describe('pokox:// launcher protocol', () => {
  it('accepts valid 3-24 character words', () => {
    expect(isValidGameWord('bakery')).toBe(true);
    expect(isValidGameWord('SecretV1?')).toBe(true);
  });

  it('rejects invalid words and unsafe characters', () => {
    expect(isValidGameWord('ab')).toBe(false);
    expect(isValidGameWord('a'.repeat(25))).toBe(false);
    expect(isValidGameWord('bad/path')).toBe(false);
    expect(() => buildPokoPlayUri('bad/path', HANDLE)).toThrow();
  });

  it('accepts 64-hex-character launch handles only', () => {
    expect(isValidLaunchHandle(HANDLE)).toBe(true);
    expect(isValidLaunchHandle(HANDLE.toUpperCase())).toBe(true);
    expect(isValidLaunchHandle('a'.repeat(63))).toBe(false);
    expect(isValidLaunchHandle('z'.repeat(64))).toBe(false);
    expect(isValidLaunchHandle('')).toBe(false);
  });

  it('builds the deep link with the required handle parameter', () => {
    expect(buildPokoPlayUri('bakery', HANDLE)).toBe(`pokox://play/bakery?handle=${HANDLE}`);
    expect(() => buildPokoPlayUri('bakery', 'short')).toThrow();
    expect(() => buildPokoPlayUri('bakery', '')).toThrow();
  });

  it('parses a well-formed deep link back to word and handle', () => {
    const uri = buildPokoPlayUri('bakery', HANDLE);
    expect(parsePokoPlayUri(uri)).toEqual({ word: 'bakery', handle: HANDLE });
  });

  it('requires the handle parameter in the new flow', () => {
    expect(parsePokoPlayUri('pokox://play/bakery')).toBeNull();
    expect(parsePokoPlayUri(`pokox://play/bakery?handle=${'x'.repeat(64)}`)).toBeNull();
    expect(parsePokoPlayUri('pokox://play/bakery?handle=not-hex')).toBeNull();
  });

  it('rejects non-play schemes, malformed URIs and bad words', () => {
    expect(parsePokoPlayUri('pokox://join/room_42')).toBeNull();
    expect(parsePokoPlayUri('https://example.com/play?handle=x')).toBeNull();
    expect(parsePokoPlayUri('not a uri')).toBeNull();
    expect(parsePokoPlayUri(`pokox://play/ab?handle=${HANDLE}`)).toBeNull();
  });

  it('builds valid invite URIs and rejects invalid invite codes', () => {
    expect(buildPokoJoinUri('room_42')).toBe('pokox://join/room_42');
    expect(() => buildPokoJoinUri('x')).toThrow();
  });
});
