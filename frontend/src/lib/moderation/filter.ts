import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';

export interface ModerationResult {
  allowed: boolean;
  sanitized: string;
  flagged: boolean;
  reasons: string[];
}

const LEETSPEAK_MAP: Record<string, string> = {
  '0': 'o',
  '1': 'i',
  '!': 'i',
  '3': 'e',
  '4': 'a',
  '@': 'a',
  '5': 's',
  '$': 's',
  '7': 't',
  '8': 'b',
  '9': 'g',
};

const BLOCKED_PATTERNS: RegExp[] = [
  /free\s+pokoins/i,
  /free\s+robux/i,
  /discord\.gg\//i,
  /bit\.ly\//i,
  /tinyurl\.com\//i,
  /send\s+(me\s+)?your\s+password/i,
  /give\s+(me\s+)?your\s+password/i,
  /token\s+logger/i,
  /cookie\s+logger/i,
];

interface CompiledPhrase {
  phrase: string;
  regex: RegExp;
  masked: string;
}

interface LoadedDictionary {
  singleWords: Set<string>;
  multiWordPhrases: CompiledPhrase[];
}

let cachedDict: LoadedDictionary | null = null;

function normalizeText(input: string): string {
  return input
    .normalize('NFKD')
    .replace(/[\u0300-\u036f]/g, '')
    .replace(/[\u200B-\u200F\u202A-\u202E\u2060\uFEFF]/g, '')
    .toLowerCase()
    .split('')
    .map((ch) => LEETSPEAK_MAP[ch] ?? ch)
    .join('')
    .replace(/(.)\1{2,}/g, '$1$1');
}

function loadDictionary(): LoadedDictionary {
  if (cachedDict) return cachedDict;
  const candidates = [
    resolve(process.cwd(), '..', 'censored.json'),
    resolve(process.cwd(), 'censored.json'),
  ];
  const singleWords = new Set<string>();
  const multiWordPhrases: CompiledPhrase[] = [];

  for (const filePath of candidates) {
    try {
      const raw = readFileSync(filePath, 'utf8');
      const parsed = JSON.parse(raw) as unknown;
      if (Array.isArray(parsed)) {
        for (const item of parsed) {
          if (typeof item !== 'string') continue;
          const clean = normalizeText(item.trim());
          if (!clean) continue;
          if (clean.includes(' ')) {
            multiWordPhrases.push({
              phrase: clean,
              regex: new RegExp(`(?<![\\p{L}\\p{N}])${escapeRegex(clean)}(?![\\p{L}\\p{N}])`, 'giu'),
              masked: '#'.repeat(Math.max(3, clean.length)),
            });
          } else {
            singleWords.add(clean);
          }
        }
        break;
      }
    } catch {
      // try next path
    }
  }

  cachedDict = { singleWords, multiWordPhrases };
  return cachedDict;
}

function escapeRegex(value: string): string {
  return value.replace(/[.*+?^${}()|[\]\\]/g, '\\$&');
}

export function moderateText(input: string): ModerationResult {
  const dict = loadDictionary();
  const normalized = normalizeText(input);
  const reasons: string[] = [];

  // 1. Scam / phishing link checks (hard block)
  for (const re of BLOCKED_PATTERNS) {
    if (re.test(normalized) || re.test(input)) {
      return {
        allowed: false,
        sanitized: '',
        flagged: true,
        reasons: [`pattern:${re.source}`],
      };
    }
  }

  let sanitized = input;

  // 2. Whole-token matching avoids the Scunthorpe problem ("class", "classic", "assassin").
  const tokens = input.match(/[\p{L}\p{N}@!$]+/gu) ?? [];
  for (const token of tokens) {
    const normToken = normalizeText(token);
    if (normToken.length >= 2 && dict.singleWords.has(normToken)) {
      reasons.push(`word:${normToken}`);
      const masked = '#'.repeat(Math.max(3, token.length));
      sanitized = sanitized.replace(new RegExp(`(?<![\\p{L}\\p{N}])${escapeRegex(token)}(?![\\p{L}\\p{N}])`, 'gu'), masked);
    }
  }

  // 3. Multi-word phrases (pre-compiled boundary regexes, gated by fast substring check)
  for (const entry of dict.multiWordPhrases) {
    if (normalized.includes(entry.phrase)) {
      entry.regex.lastIndex = 0;
      if (entry.regex.test(normalized)) {
        reasons.push(`phrase:${entry.phrase}`);
        entry.regex.lastIndex = 0;
        sanitized = sanitized.replace(entry.regex, entry.masked);
      }
    }
  }

  return {
    allowed: true,
    sanitized,
    flagged: reasons.length > 0,
    reasons: [...new Set(reasons)],
  };
}
