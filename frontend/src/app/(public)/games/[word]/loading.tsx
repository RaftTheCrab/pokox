export default function GameDetailLoading() {
  return (
    <main className="discovery-page detail-page" aria-busy="true" aria-label="Loading experience">
      <div className="breadcrumb">
        <div className="skeleton skeleton-line" style={{ width: 150, height: 12 }} />
      </div>

      <div className="detail-hero">
        <div className="detail-copy">
          <div className="skeleton skeleton-line short" style={{ width: 180 }} />
          <div className="skeleton skeleton-line" style={{ width: '88%', height: 56 }} />
          <div className="skeleton skeleton-line" style={{ width: '100%', height: 14 }} />
          <div className="skeleton skeleton-line" style={{ width: '76%', height: 14 }} />
          <div className="skeleton" style={{ width: 190, height: 46, borderRadius: 8, marginTop: 8 }} />
        </div>
        <div className="detail-art">
          <div className="skeleton" style={{ width: '100%', height: '100%', borderRadius: 0 }} />
        </div>
      </div>

      <div className="detail-facts">
        {[0, 1, 2, 3].map((item) => (
          <div className="fact" key={item}>
            <div className="skeleton skeleton-line short" style={{ width: 72 }} />
            <div className="skeleton skeleton-line" style={{ width: 110, height: 16 }} />
          </div>
        ))}
      </div>
    </main>
  );
}
