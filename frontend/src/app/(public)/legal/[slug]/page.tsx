import { LegalDocView } from '@/components/legal/LegalDocView';

export default async function LegalSlugPage({ params }: { params: Promise<{ slug: string }> }) {
  const { slug } = await params;
  return <LegalDocView slug={slug} />;
}
