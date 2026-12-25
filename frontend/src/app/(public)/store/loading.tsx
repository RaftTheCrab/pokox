import { Skeleton, SkeletonCard } from '@/components/ui/Skeleton';

export default function StoreLoading() {
  return (
    <main style={{ maxWidth: 1180, margin: '1.5rem auto', padding: '0 1.25rem' }} aria-busy="true" aria-label="Loading store">
      <Skeleton width={150} height={20} radius={6} style={{ marginBottom: '1.25rem' }} />
      <div
        style={{
          display: 'grid',
          gridTemplateColumns: 'repeat(auto-fill, minmax(210px, 1fr))',
          gap: '1.1rem',
        }}
      >
        {[0, 1, 2, 3, 4, 5, 6, 7].map((item) => (
          <SkeletonCard key={item} />
        ))}
      </div>
    </main>
  );
}
