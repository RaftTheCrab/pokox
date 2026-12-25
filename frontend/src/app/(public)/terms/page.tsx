import type { Metadata } from 'next';
import { LegalDocView } from '@/components/legal/LegalDocView';

export const metadata: Metadata = {
  title: 'Terms of Service',
};

export default function TermsPage() {
  return <LegalDocView slug="tos" />;
}
