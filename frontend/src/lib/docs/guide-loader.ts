import { readFileSync } from 'node:fs';
import { resolve } from 'node:path';

export interface GuideDoc {
  id: string;
  title: string;
  content: string;
}

function readRepoFile(relPath: string, fallback: string): string {
  try {
    return readFileSync(resolve(process.cwd(), '..', relPath), 'utf8');
  } catch {
    return fallback;
  }
}

export function loadGuideDocs(): GuideDoc[] {
  return [
    {
      id: 'faq',
      title: 'Frequently Asked Questions',
      content: readRepoFile('FAQ.md', '# FAQ\n\nPokoX is a free, non-profit 3D game platform.'),
    },
    {
      id: 'mute',
      title: 'Mute Language',
      content: readRepoFile(
        'mute/README.md',
        '# Mute\n\nMute is a statically typed, deterministic scripting language for PokoX.',
      ),
    },
    {
      id: 'build',
      title: 'Building from Source',
      content: readRepoFile(
        'docs/build.md',
        '# Building from Source\n\nRequires CMake 3.28+, C++20, Git, and Python 3.9+.',
      ),
    },
  ];
}
