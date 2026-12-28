// OD-1 PR1 — accent-preset + theme-mapping tests.
//
// Part 1 (jsdom): the 4 accent presets in lib/theme/appearance.ts keep
// runtime-overriding --poko-blue / --poko-blue-hover on documentElement.
// Part 2 (file contract): the Tailwind @theme mapping in globals.css must
// reference those custom properties — never hardcode the accent hex — so the
// runtime override actually reaches every accent utility.
//
// @vitest-environment jsdom
import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';
import { afterEach, describe, expect, it } from 'vitest';
import { ACCENT_PRESETS, applyAccentPreset, hydrateAppearance } from '@/lib/theme/appearance';

afterEach(() => {
  document.documentElement.removeAttribute('style');
  document.documentElement.setAttribute('data-theme', 'dark');
});

describe('accent presets (runtime override)', () => {
  it('writes --poko-blue/--poko-blue-hover inline on documentElement', () => {
    const preset = applyAccentPreset('violet');
    expect(preset).not.toBeNull();
    expect(preset?.color).toBe('#7c3aed');
    expect(document.documentElement.style.getPropertyValue('--poko-blue')).toBe('#7c3aed');
    expect(document.documentElement.style.getPropertyValue('--poko-blue-hover')).toBe('#8b5cf6');
  });

  it('covers all four presets through the same runtime path', () => {
    for (const preset of ACCENT_PRESETS) {
      document.documentElement.removeAttribute('style');
      const applied = applyAccentPreset(preset.id);
      expect(applied?.color).toBe(preset.color);
      expect(document.documentElement.style.getPropertyValue('--poko-blue')).toBe(preset.color);
      expect(document.documentElement.style.getPropertyValue('--poko-blue-hover')).toBe(preset.hover);
    }
  });

  it('rejects an unknown preset without touching the accent', () => {
    expect(applyAccentPreset('nope')).toBeNull();
    expect(document.documentElement.style.getPropertyValue('--poko-blue')).toBe('');
  });

  it('re-applies the saved accent on hydrate', () => {
    applyAccentPreset('emerald');
    // Simulate a fresh page: hydrate reads localStorage and re-lands the
    // inline override.
    document.documentElement.removeAttribute('style');
    const hydrated = hydrateAppearance();
    expect(hydrated.accentId).toBe('emerald');
    expect(document.documentElement.style.getPropertyValue('--poko-blue')).toBe('#00b06f');
  });
});

describe('Tailwind @theme mapping keeps --poko-* the accent source of truth', () => {
  // process.cwd() is the frontend root under vitest; import.meta.url is not a
  // file URL in the jsdom environment.
  const css = readFileSync(resolve(process.cwd(), 'src/styles/globals.css'), 'utf8');
  const themeStart = css.indexOf('@theme');
  const themeBlock = css.slice(themeStart, css.indexOf('}', themeStart) + 1);

  it('maps the accent tokens through var(--poko-blue), not a hardcoded hex', () => {
    expect(themeBlock).toContain('--color-accent: var(--poko-blue)');
    expect(themeBlock).toContain('--color-accent-hover: var(--poko-blue-hover)');
    // A hardcoded value here would freeze the accent at build time and the
    // runtime preset overrides would stop landing.
    expect(themeBlock).not.toMatch(/#335fff|#4c73ff/);
  });

  it('binds the dark variant to the data-theme attribute', () => {
    expect(css).toContain("@custom-variant dark (&:where([data-theme='dark'], [data-theme='dark'] *))");
  });

  it('imports the Tailwind theme + utilities layers before the token sheet', () => {
    const tailwindImport = css.indexOf("@import 'tailwindcss/theme.css'");
    const utilitiesImport = css.indexOf("@import 'tailwindcss/utilities.css'");
    const tokenImport = css.indexOf("@import './tokens/pokox-dark.css'");
    expect(tailwindImport).toBeGreaterThan(-1);
    expect(utilitiesImport).toBeGreaterThan(-1);
    expect(tailwindImport).toBeLessThan(tokenImport);
    expect(utilitiesImport).toBeLessThan(tokenImport);
  });
});
