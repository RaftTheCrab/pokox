import { describe, expect, it } from 'vitest';
import { applySend, seedMessages } from '@/lib/chat';

describe('seedMessages', () => {
  it('seeds a non-empty simulated feed with a system note', () => {
    const seeded = seedMessages('Poko Bakery');
    expect(seeded.length).toBeGreaterThanOrEqual(2);
    expect(seeded.some((m) => m.author === 'system')).toBe(true);
    expect(seeded.some((m) => m.text.includes('Poko Bakery'))).toBe(true);
  });
});

describe('applySend', () => {
  it('appends the message as mine', () => {
    const next = applySend(seedMessages('Poko Bakery'), 'hello world');
    const last = next[next.length - 1];
    expect(last.author).toBe('You');
    expect(last.text).toBe('hello world');
  });

  it('ignores empty and whitespace-only messages', () => {
    const seeded = seedMessages('Poko Bakery');
    expect(applySend(seeded, '   ')).toBe(seeded);
    expect(applySend(seeded, '')).toBe(seeded);
  });

  it('trims surrounding whitespace', () => {
    const next = applySend(seedMessages('Poko Bakery'), '  hi  ');
    expect(next[next.length - 1].text).toBe('hi');
  });

  it('caps very long messages instead of dropping them', () => {
    const next = applySend(seedMessages('Poko Bakery'), 'x'.repeat(900));
    expect(next[next.length - 1].text.length).toBeLessThanOrEqual(500);
  });
});
