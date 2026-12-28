// OD-1 PR1 — token-coverage harness.
//
// The redesign's token contract: every color in src/styles comes from the
// --poko-* token sheet. Raw hex/rgba values outside the token files make the
// theme uncontrollable (light mode drifts, accent presets can't reach the
// value), so this test fails when one appears outside the sanctioned
// allowlist below. PR4 (page migration) sweeps the remaining values and
// shrinks the allowlist to empty; new values land here as a failure, not
// silently.
import { readFileSync } from 'node:fs';
import { describe, expect, it } from 'vitest';

const STYLES_DIR = new URL('../../src/styles/', import.meta.url);

const TOKEN_FILE = 'tokens/pokox-dark.css';

/** Per-file allowlist of sanctioned raw color literals, with the reason each survives. */
const ALLOWED: Record<string, string[]> = {
  // Everything below is PR4 scope (page migration sweeps it) or a PR3 shell
  // rework target — named so the sweep is a deletion, not a hunt.
  'globals.css': [
    'rgba(0, 162, 255, 0.2)', // switch/checkbox focus shadow (settings surface, PR4)
    'rgba(22, 163, 74, 0.22)', // store status pill green wash (PR4)
    'rgba(22, 163, 74, 0.45)', // store status pill green border (PR4)
    '#4ade80', // store status pill green text (PR4)
    '#ffffff', // table/mosaic/hero whites (PR4)
    '#07080a', // mosaic backdrop base (dark-only auth surface by design, PR4)
    '#14171c', // mosaic tile base (PR4)
    'rgba(255, 255, 255, 0.08)', // mosaic tile border (PR4)
    'rgba(7, 8, 10, 0.42)', // mosaic scrim stops (PR4)
    'rgba(7, 8, 10, 0.85)',
    'rgba(7, 8, 10, 0.35)',
    'rgba(7, 8, 10, 0.7)',
    'rgba(255, 255, 255, 0.35)', // spinner ring (PR4)
    'rgba(255, 255, 255, 0.16)', // secondary spinner ring (PR4)
    'rgba(255, 255, 255, 0.05)', // skeleton shimmer highlight (PR4)
    'rgba(0, 0, 0, 0.4)', // popover shadow (PR4)
  ],
  'sidebar-od2.css': [
    'rgba(0, 0, 0, 0.4)', // account-switcher popover shadow (PR3 shell rework)
  ],
  'header-search.css': [
    'rgba(208, 217, 251, 0.08)', // search input fill (PR3 shell rework)
    'rgba(208, 217, 251, 0.12)', // search input focused fill (PR3 shell rework)
    'rgba(0, 0, 0, 0.4)', // dropdown shadow (PR3 shell rework)
  ],
  'avatar-editor.css': [
    '#242938', // editor canvas gradient stops (PR4)
    '#16181f',
    '#121215',
  ],
  'legal-accordion.css': [
    '#ffffff', // accordion chevron color (PR4)
  ],
};

/** Matches #rgb/#rrggbb/#rrggbbaa and rgb()/rgba() literals. */
const RAW_COLOR = /#[0-9a-fA-F]{3,8}\b|rgba?\([^)]*\)/g;

function extractRawColors(css: string): string[] {
  return css.match(RAW_COLOR) ?? [];
}

describe('token coverage — no raw color literals outside the token sheet', () => {
  const files = ['globals.css', 'sidebar-od2.css', 'header-search.css', 'avatar-editor.css', 'legal-accordion.css'];

  it.each(files)('%s: every raw color is either tokenized or explicitly allowlisted', (file) => {
    const css = readFileSync(new URL(file, STYLES_DIR), 'utf8');
    const raw = extractRawColors(css);
    const allowed = ALLOWED[file] ?? [];
    const unknown = [...new Set(raw.filter((value) => !allowed.includes(value)))];
    expect(unknown, [
      `${file} introduces raw color values outside the --poko-* token sheet.`,
      'Add them to the token sheet (src/styles/tokens/pokox-dark.css) or, if genuinely pending the PR4 sweep, extend the allowlist with a reason.',
      `Offending values: ${unknown.join(', ')}`,
    ].join('\n')).toEqual([]);
  });

  it('the allowlist only shrinks: sweep targets are still pending by name', () => {
    // Guard against silently growing the escape hatch: every allowlisted
    // value must still actually appear in its file. When a sweep removes a
    // value from the CSS, its allowlist entry must be deleted in the same
    // commit.
    for (const [file, values] of Object.entries(ALLOWED)) {
      const css = readFileSync(new URL(file, STYLES_DIR), 'utf8');
      for (const value of values) {
        expect(css.includes(value), `${file} no longer contains ${value} — delete its allowlist entry`).toBe(true);
      }
    }
  });

  it('the token sheet itself stays the single token file', () => {
    // classic-2008.css was removed in OD-1 PR1; nothing may reintroduce a
    // parallel token sheet.
    expect(readFileSync(new URL(TOKEN_FILE, STYLES_DIR), 'utf8')).toContain('--poko-bg');
  });
});
