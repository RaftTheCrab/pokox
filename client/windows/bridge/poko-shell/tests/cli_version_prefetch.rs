//! CLI-17 and CLI-18 acceptance tests.
//!
//! Pulled in by path until lib.rs re-exports these modules.

#[path = "../src/version_ux.rs"]
mod version_ux;
#[path = "../src/chunk_prefetch.rs"]
mod chunk_prefetch;

use chunk_prefetch::{ChunkPrefetchQueue, PrefetchState};
use version_ux::{UpdateStage, VersionUx};

// ---------------------------------------------------------------- CLI-17

#[test]
fn cli17_version_states_and_progress_are_displayable() {
    let mut ux = VersionUx::new("alpha", 10);
    assert_eq!(ux.stage(), UpdateStage::Idle);
    assert!(ux.version_state_is_displayable());

    ux.begin_check();
    assert_eq!(ux.stage(), UpdateStage::Checking);
    assert!(ux.apply_latest("bravo", 11, "https://cdn.poko.gg/pokox.exe"));
    assert_eq!(ux.stage(), UpdateStage::Available);
    assert_eq!(ux.current_word(), "alpha");
    assert_eq!(ux.latest_word(), "bravo");
    assert_eq!(ux.installer_url(), Some("https://cdn.poko.gg/pokox.exe"));
    assert!(ux.version_state_is_displayable());

    assert!(!ux.begin_download(0), "zero-byte download refused");
    assert!(ux.begin_download(1_000));
    assert_eq!(ux.stage(), UpdateStage::Downloading);
    assert!(ux.record_progress(400));
    assert_eq!(ux.progress_percent(), Some(40));
    assert!(!ux.record_progress(399), "progress cannot move backwards");
    assert!(!ux.record_progress(1_001), "progress cannot exceed total");
    assert!(ux.record_progress(1_000));
    assert_eq!(ux.stage(), UpdateStage::ReadyToInstall);
    assert_eq!(ux.progress_percent(), Some(100));
    assert!(ux.version_state_is_displayable());
}

#[test]
fn cli17_same_or_older_build_is_current() {
    let mut ux = VersionUx::new("alpha", 10);
    assert!(ux.apply_latest("alpha", 10, "https://cdn.poko.gg/pokox.exe"));
    assert_eq!(ux.stage(), UpdateStage::Current);
    assert!(ux.version_state_is_displayable());
    assert!(!ux.begin_download(100), "nothing to download when current");
}

#[test]
fn cli17_refuses_github_api_and_preserves_failure_reason() {
    let mut ux = VersionUx::new("alpha", 10);
    assert!(!ux.apply_latest("bravo", 11, "https://api.github.com/repos/poko/releases"));
    assert_eq!(ux.stage(), UpdateStage::Failed);
    assert_eq!(ux.error(), Some("invalid client/latest response"));
    assert!(ux.version_state_is_displayable());

    let mut plain = VersionUx::new("alpha", 10);
    assert!(!plain.apply_latest("bravo", 11, "http://cdn.poko.gg/pokox.exe"), "plain http refused");
    let mut blank = VersionUx::new("alpha", 10);
    assert!(!blank.apply_latest("", 11, "https://cdn.poko.gg/pokox.exe"), "blank word refused");
}

// ---------------------------------------------------------------- CLI-18

#[test]
fn cli18_prefetch_prioritises_distance_and_caps_concurrency() {
    let mut queue = ChunkPrefetchQueue::new(2);
    assert_eq!(queue.max_in_flight(), 2);
    assert!(queue.enqueue("far", 3));
    assert!(queue.enqueue("near-a", 1));
    assert!(queue.enqueue("near-b", 1));
    assert!(queue.enqueue("mid", 2));
    assert!(!queue.enqueue("near-a", 0), "duplicate queued id refused");
    assert_eq!(queue.queued_len(), 4);
    assert!(queue.invariants_hold());

    let first = queue.next_batch();
    assert_eq!(
        first.iter().map(|item| item.chunk_id.as_str()).collect::<Vec<_>>(),
        vec!["near-a", "near-b"]
    );
    assert!(first[0].sequence() < first[1].sequence(), "equal distance is FIFO");
    assert_eq!(queue.in_flight_len(), 2);
    assert!(queue.next_batch().is_empty(), "no slot past max_in_flight");
    assert_eq!(queue.state("near-a"), Some(PrefetchState::InFlight));

    assert!(queue.complete("near-a"));
    assert!(!queue.complete("near-a"), "cannot complete twice");
    assert_eq!(queue.state("near-a"), Some(PrefetchState::Ready));
    assert!(!queue.enqueue("near-a", 0), "ready chunk never queues again");

    let second = queue.next_batch();
    assert_eq!(second.len(), 1);
    assert_eq!(second[0].chunk_id, "mid");
    assert!(queue.invariants_hold());
}

#[test]
fn cli18_failure_frees_slot_and_allows_explicit_retry() {
    let mut queue = ChunkPrefetchQueue::new(1);
    assert!(!queue.enqueue("", 1), "blank id refused");
    assert!(queue.enqueue("zone-b/chunk-7", 1));
    assert_eq!(queue.state("zone-b/chunk-7"), Some(PrefetchState::Queued));
    assert_eq!(queue.next_batch().len(), 1);
    assert!(queue.fail("zone-b/chunk-7"));
    assert_eq!(queue.state("zone-b/chunk-7"), Some(PrefetchState::Failed));
    assert_eq!(queue.in_flight_len(), 0);

    assert!(queue.enqueue("zone-b/chunk-7", 1), "failed chunk can retry");
    assert_eq!(queue.state("zone-b/chunk-7"), Some(PrefetchState::Queued));
    assert!(queue.cancel_queued("zone-b/chunk-7"));
    assert!(!queue.cancel_queued("zone-b/chunk-7"));
    assert_eq!(queue.state("zone-b/chunk-7"), None);
    assert!(queue.invariants_hold());
}

#[test]
fn cli18_zero_limit_is_clamped_to_one() {
    let mut queue = ChunkPrefetchQueue::new(0);
    assert_eq!(queue.max_in_flight(), 1);
    assert!(queue.enqueue("a", 1));
    assert!(queue.enqueue("b", 1));
    assert_eq!(queue.next_batch().len(), 1);
    assert!(queue.next_batch().is_empty());
    assert!(queue.invariants_hold());
}
