import type { Metadata } from 'next';
import '@/styles/globals.css';
import '@/styles/sidebar-od2.css';
import { Navbar } from '@/components/layout/Navbar';
import { SidebarNav } from '@/components/layout/SidebarNav';
import { Footer } from '@/components/layout/Footer';

export const metadata: Metadata = {
  title: 'PokoX',
  description: 'PokoX 3D game platform and Poko Studio for Windows and Android.',
};

export default function RootLayout({
  children,
}: Readonly<{
  children: React.ReactNode;
}>) {
  return (
    <html lang="en" data-theme="dark" suppressHydrationWarning>
      <body style={{ display: 'flex', flexDirection: 'column', minHeight: '100dvh' }}>
        <Navbar />
        <SidebarNav />
        <div className="poko-shell-main" style={{ flex: '1 0 auto' }}>{children}</div>
        <Footer />
      </body>
    </html>
  );
}
