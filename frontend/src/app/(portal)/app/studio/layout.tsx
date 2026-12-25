import type { Metadata } from 'next';
import { CreatorShell } from '@/components/layout/CreatorShell';

export const metadata: Metadata = {
  title: {
    default: 'Creator Hub',
    template: '%s - PokoX Creator',
  },
};

export default function StudioLayout({ children }: { children: React.ReactNode }) {
  return <CreatorShell>{children}</CreatorShell>;
}
