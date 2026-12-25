export type ThemeMode = 'dark' | 'light';

export interface AccentPreset {
  id: string;
  label: string;
  color: string;
  hover: string;
}

export const ACCENT_PRESETS: readonly AccentPreset[] = [
  { id: 'cobalt', label: 'Default Blue', color: '#335fff', hover: '#4c73ff' },
  { id: 'emerald', label: 'Emerald', color: '#00b06f', hover: '#00c47c' },
  { id: 'violet', label: 'Cosmic', color: '#7c3aed', hover: '#8b5cf6' },
  { id: 'amber', label: 'Solar', color: '#d97706', hover: '#f59e0b' },
];

const THEME_STORAGE_KEY = 'pokox_theme';
const ACCENT_STORAGE_KEY = 'pokox_accent';

export function applyThemeMode(mode: ThemeMode): void {
  document.documentElement.setAttribute('data-theme', mode);
  try {
    localStorage.setItem(THEME_STORAGE_KEY, mode);
  } catch {
    // ignore storage errors
  }
}

export function applyAccentPreset(id: string): AccentPreset | null {
  const preset = ACCENT_PRESETS.find((item) => item.id === id);
  if (!preset) return null;
  document.documentElement.style.setProperty('--poko-blue', preset.color);
  document.documentElement.style.setProperty('--poko-blue-hover', preset.hover);
  try {
    localStorage.setItem(ACCENT_STORAGE_KEY, preset.id);
  } catch {
    // ignore storage errors
  }
  return preset;
}

export function hydrateAppearance(): { theme: ThemeMode; accentId: string } {
  let theme: ThemeMode = 'dark';
  let accentId = 'cobalt';
  try {
    const savedTheme = localStorage.getItem(THEME_STORAGE_KEY);
    if (savedTheme === 'light' || savedTheme === 'dark') {
      theme = savedTheme;
      document.documentElement.setAttribute('data-theme', theme);
    }
    const savedAccent = localStorage.getItem(ACCENT_STORAGE_KEY);
    if (savedAccent) {
      const preset = ACCENT_PRESETS.find((item) => item.id === savedAccent);
      if (preset) {
        accentId = preset.id;
        document.documentElement.style.setProperty('--poko-blue', preset.color);
        document.documentElement.style.setProperty('--poko-blue-hover', preset.hover);
      }
    }
  } catch {
    // ignore storage errors
  }
  return { theme, accentId };
}
