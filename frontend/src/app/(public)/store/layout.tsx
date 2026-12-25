import type { Metadata } from 'next';

export const metadata: Metadata = { title: 'Marketplace' };

export default function StoreLayout({ children }: { children: React.ReactNode }) {
  return children;
}
