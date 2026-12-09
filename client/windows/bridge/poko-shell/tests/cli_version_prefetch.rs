//! CLI-17 and CLI-18 acceptance tests.

#[path = "../src/version_ux.rs"]
mod version_ux;
#[path = "../src/chunk_prefetch.rs"]
mod chunk_prefetch;

use chunk_prefetch::{ChunkPrefetchQueue, PrefetchState};
use version_ux::{UpdateState, VersionUxPanel};

// ---------------------------------------------------------------- CLI-17

#[test]
fn cli17_version_ux_shows_update_and_install_state() {
    let mut panel = VersionUxPanel::default();
    assert!(!panel.version_ux_shown());
    assert_eq!(panel.state(), UpdateState::Idle);
    assert_eq!(panel.state().label(), "Idle");

    panel.set_current("0.4.1", 41);
    assert!(panel.version_ux_shown());
    assert_eq!(panel.current_version(), "0.4.1");
    assert_eq!(panel.current_position(), 41);

    panel.set_state(UpdateState::Checking);
    assert_eq!(panel.state().label(), "Checking for updates\u{2026}");
    panel.set_available("0.4.2", 42);
    assert!(panel.update_available());
    assert_eq!(panel.available_version(), Some("0.4.2"));
    assert_eq!(panel.state(), UpdateState::Downloading);
    assert!(!panel.state().is_actionable());

    panel.set_download_progress(99);
    assert_eq!(panel.download_progress_percent(), 99);
    assert!(!panel.is_ready_to_install());
    panel.set_download_progress(100);
    assert!(panel.is_ready_to_install());
    assert!(panel.state().is_actionable());
    assert_eq!(panel.state().label(), "Ready to install");

    panel.set_state(UpdateState::Installing);
    assert_eq!(panel.state().label(), "Installing\u{2026}");
    panel.set_failed();
    assert_eq!(panel.state(), UpdateState::Failed);
    assert_eq!(panel.state().label(), "Update failed");
}

#[test]
fn cli17_same_or_older_build_is_up_to_date() {
    let mut panel = VersionUxPanel::default();
    panel.set_current("1.0.0", 50);
    panel.set_available("1.0.0", 50);
    assert!(!panel.update_available());
    assert_eq!(panel.state(), UpdateState::UpToDate);
    panel.set_available("0.9.9", 49);
    assert!(!panel.update_available());
    assert_eq!(panel.state(), UpdateState::UpToDate);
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
    assert!(queue.invariants_hold());

    let first = queue.next_batch();
    assert_eq!(first.iter().map(|item| item.chunk_id.as_str()).collect::<Vec<_>>(),
               vec!["near-a", "near-b"]);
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
    assert!(!queue.enqueue("", 1));
    assert!(queue.enqueue("zone-b/chunk-7", 1));
    assert_eq!(queue.state("zone-b/chunk-7"), Some(PrefetchState::Queued));
    let batch = queue.next_batch();
    assert_eq!(batch.len(), 1);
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
