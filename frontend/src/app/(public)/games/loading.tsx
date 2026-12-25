import { Skeleton, SkeletonCard } from '@/components/ui/Skeleton';

export default function GamesLoading() {
  return (
    <main className="discovery-page catalog-page" aria-busy="true" aria-label="Loading experiences">
      <div className="page-heading">
        <div style={{ width: '100%' }}>
          <Skeleton width={190} style={{ marginBottom: 16 }} />
          <Skeleton width="min(620px, 82%)" height={58} />
        </div>
      </div>

      <Skeleton
        variant="block"
        width={440}
        height={46}
        radius={999}
        style={{ maxWidth: '100%', margin: '1.4rem 0 1rem' }}
      />

      <div className="catalog-skeleton">
        {[0, 1].map((item) => (
          <SkeletonCard key={item} />
        ))}
      </div>
    </main>
  );
}
