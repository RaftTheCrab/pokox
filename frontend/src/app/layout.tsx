import type { Metadata } from 'next';
import { Plus_Jakarta_Sans, Space_Grotesk } from 'next/font/google';
import '@/styles/globals.css';
import '@/styles/sidebar-od2.css';
import '@/styles/header-search.css';
import '@/styles/avatar-editor.css';
import '@/styles/legal-accordion.css';
import { Navbar } from '@/components/layout/Navbar';
import { SidebarNav } from '@/components/layout/SidebarNav';
import { Footer } from '@/components/layout/Footer';
import { ChatWidget } from '@/components/layout/ChatWidget';
import { SessionProvider } from '@/components/auth/SessionProvider';

const fontBody = Plus_Jakarta_Sans({
  subsets: ['latin'],
  weight: ['400', '500', '600', '700', '800'],
  variable: '--font-body',
  display: 'swap',
});

const fontDisplay = Space_Grotesk({
  subsets: ['latin'],
  weight: ['500', '600', '700'],
  variable: '--font-display',
  display: 'swap',
});

export const metadata: Metadata = {
  title: {
    default: 'PokoX',
    template: '%s - PokoX',
  },
  description: 'PokoX 3D game platform and Poko Studio for Windows and Android.',
  icons: {
    icon: '/images/branding/pokox-logo.svg',
    shortcut: '/images/branding/pokox-logo.svg',
    apple: '/images/branding/pokox-logo.svg',
  },
};

export default function RootLayout({
  children,
}: Readonly<{
  children: React.ReactNode;
}>) {
  return (
    <html
      lang="en"
      data-theme="dark"
      className={`${fontBody.variable} ${fontDisplay.variable}`}
      suppressHydrationWarning
    >
      <body style={{ display: 'flex', flexDirection: 'column', minHeight: '100dvh' }}>
        <a href="#poko-main-content" className="skip-link">
          Skip to content
        </a>
        <SessionProvider>
          <Navbar />
          <SidebarNav />
          <div
            id="poko-main-content"
            tabIndex={-1}
            // Main-content offset on Tailwind utilities (OD-1 PR1, PR3): the
            // ≤960px bottom strip is gone (drawer replaces it), so only the
            // ≤640px two-row header needs extra offset. The poko-shell-main
            // class stays for the auth-pin/studio/legal zero-padding
            // overrides in globals.css (unlayered CSS correctly wins over the
            // utility layer).
            className="poko-shell-main pt-header max-[640px]:pt-[var(--poko-header-h-compact)]"
            style={{ flex: '1 0 auto', outline: 'none' }}
          >
            {children}
          </div>
          <Footer />
          <ChatWidget />
        </SessionProvider>
      </body>
    </html>
  );
}
