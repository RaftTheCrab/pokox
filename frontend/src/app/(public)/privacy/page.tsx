import type { Metadata } from 'next';
import { LegalDocView } from '@/components/legal/LegalDocView';

export const metadata: Metadata = {
  title: 'Privacy Policy',
};

export default function PrivacyPage() {
  return <LegalDocView slug="privacy" />;
}
