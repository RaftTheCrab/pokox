import type { Metadata } from 'next';

export const metadata: Metadata = { title: 'Avatar' };

export default function AvatarLayout({ children }: { children: React.ReactNode }) {
  return children;
}
