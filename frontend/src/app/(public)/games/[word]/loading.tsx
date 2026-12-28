import { Skeleton, SkeletonCard } from '@/components/ui/Skeleton';

/** Loading placeholder mirroring the detail page's hero + tabs shape. */
export default function GameDetailLoading() {
  return (
    <main className="detail-page" aria-busy="true" aria-label="Loading experience">
      <Skeleton width={170} style={{ marginBottom: 16 }} />
      <div className="detail-hero">
        <Skeleton variant="block" width="100%" height={320} radius={12} />
        <div className="flex min-w-0 flex-col gap-3">
          <Skeleton width={260} height={34} />
          <Skeleton width={130} />
          <Skeleton variant="block" width="100%" height={60} radius={8} />
          <Skeleton variant="block" width="100%" height={38} radius={8} />
        </div>
      </div>
      <Skeleton variant="block" width="100%" height={48} radius={8} style={{ marginTop: '1.75rem' }} />
      <div className="mt-4 grid grid-cols-2 gap-4 sm:grid-cols-3">
        {[0, 1, 2].map((item) => (
          <SkeletonCard key={item} />
        ))}
      </div>
    </main>
  );
}
