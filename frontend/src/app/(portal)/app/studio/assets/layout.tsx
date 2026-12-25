import type { Metadata } from 'next';

export const metadata: Metadata = { title: 'Creator Store' };

export default function StudioAssetsLayout({ children }: { children: React.ReactNode }) {
  return children;
}
