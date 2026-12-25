import type { Metadata } from 'next';
import { LegalDocView } from '@/components/legal/LegalDocView';

export const metadata: Metadata = {
  title: 'Copyright & DMCA',
};

export default function DmcaPage() {
  return <LegalDocView slug="dmca" />;
}
