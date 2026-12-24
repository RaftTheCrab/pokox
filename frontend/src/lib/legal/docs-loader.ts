import { readFileSync } from 'node:fs';
import { join, resolve } from 'node:path';

export interface LegalDocMeta {
  slug: string;
  file: string;
  title: string;
}

export const LEGAL_DOCS: LegalDocMeta[] = [
  { slug: 'tos', file: 'ToS.md', title: 'Terms of Service' },
  { slug: 'privacy', file: 'Privacy-Policy.md', title: 'Privacy Policy' },
  { slug: 'childrens-privacy', file: 'Childrens-Privacy-Notice.md', title: "Children's Privacy Notice" },
  { slug: 'dmca', file: 'DMCA-Policy.md', title: 'Copyright & DMCA Takedown Policy' },
  { slug: 'eula', file: 'EULA.md', title: 'End User License Agreement (EULA)' },
  { slug: 'community-guidelines', file: 'Community-Guidelines.md', title: 'Community Guidelines' },
  { slug: 'virtual-currency', file: 'Virtual-Currency-and-Refund-Terms.md', title: 'Virtual Currency & Refund Terms' },
  { slug: 'marketplace', file: 'Marketplace-and-Exchange-Terms.md', title: 'Marketplace & Exchange Terms' },
  { slug: 'developer-agreement', file: 'Developer-Agreement.md', title: 'Developer Agreement' },
  { slug: 'moderator-conduct', file: 'Moderator-Code-of-Conduct.md', title: 'Moderator Code of Conduct' },
  { slug: 'data-map', file: 'Data-Map.md', title: 'Data Map' },
  { slug: 'dpia', file: 'DPIA.md', title: 'Data Protection Impact Assessment (DPIA)' },
  { slug: 'donor-agreement', file: 'Donor-Agreement.md', title: 'Donor Agreement' },
  { slug: 'cla', file: 'Contributor-CLA.md', title: 'Contributor License Agreement (CLA)' },
];

export function loadLegalDoc(slug: string): { meta: LegalDocMeta; content: string } | null {
  const meta = LEGAL_DOCS.find((d) => d.slug === slug);
  if (!meta) return null;

  const legalDir = resolve(process.cwd(), '..', 'docs', 'legal');
  try {
    const content = readFileSync(join(legalDir, meta.file), 'utf8');
    return { meta, content };
  } catch {
    return null;
  }
}

