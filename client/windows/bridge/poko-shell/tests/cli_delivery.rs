//! CLI-17 and CLI-18 acceptance tests.

#[path = "../src/version_ux.rs"]
mod version_ux;
#[path = "../src/chunk_prefetch.rs"]
mod chunk_prefetch;

use chunk_prefetch::{ChunkPrefetcher, ChunkRef};
use version_ux::{UpdateStage, VersionUx};

#[test]
fn cli17_version_states_and_progress_are_displayable() {
    let mut ux = VersionUx::new("alpha", 10);
    ux.begin_check();
    assert!(ux.apply_latest("bravo", 11, "https://cdn.poko.gg/pokox.exe"));
    assert_eq!(ux.stage(), UpdateStage::Available);
    assert!(ux.version_state_is_displayable());
    assert!(ux.begin_download(1_000));
    assert!(ux.record_progress(400));
    assert_eq!(ux.progress_percent(), Some(40));
    assert!(!ux.record_progress(399), "progress cannot move backwards");
    assert!(ux.record_progress(1_000));
    assert_eq!(ux.stage(), UpdateStage::ReadyToInstall);
    assert!(ux.version_state_is_displayable());
}

#[test]
fn cli17_refuses_github_api_and_preserves_failure_reason() {
    let mut ux = VersionUx::new("alpha", 10);
    assert!(!ux.apply_latest("bravo", 11, "https://api.github.com/repos/poko/releases"));
    assert_eq!(ux.stage(), UpdateStage::Failed);
    assert_eq!(ux.error(), Some("invalid client/latest response"));
    assert!(ux.version_state_is_displayable());
}

fn chunk(id: &str, distance: u16) -> ChunkRef {
    ChunkRef { id: id.into(), distance, byte_size: 4096 }
}

#[test]
fn cli18_prefetch_is_nearest_first_bounded_and_deduplicated() {
    let mut prefetch = ChunkPrefetcher::new(2, 3);
    prefetch.plan(vec![chunk("far", 9), chunk("near", 1), chunk("mid", 4), chunk("near", 2), chunk("last", 6)]);
    assert_eq!(prefetch.queued_len(), 3);
    assert!(prefetch.invariants_hold());

    let first = prefetch.take_next().unwrap();
    let second = prefetch.take_next().unwrap();
    assert_eq!(first.id, "near");
    assert_eq!(second.id, "mid");
    assert!(prefetch.take_next().is_none(), "in-flight cap enforced");
    assert!(prefetch.complete("near", true));
    assert!(prefetch.is_ready("near"));
    assert!(prefetch.take_next().is_some());
    assert!(prefetch.invariants_hold());
}

#[test]
fn cli18_unverified_chunk_never_becomes_ready() {
    let mut prefetch = ChunkPrefetcher::new(1, 2);
    prefetch.plan(vec![chunk("bad", 1)]);
    assert_eq!(prefetch.take_next().unwrap().id, "bad");
    assert!(prefetch.complete("bad", false));
    assert!(!prefetch.is_ready("bad"));
    assert!(prefetch.invariants_hold());
}
