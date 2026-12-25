//! CLI-08..CLI-13 acceptance tests for the dashboard view-models.
//!
//! The modules are pulled in by path so this test compiles even before
//! `lib.rs` declares them as `pub mod`. Once lib.rs re-exports them, swap the
//! `#[path]` includes for `use poko_shell::{...}`.

#[path = "../src/dashboard.rs"]
mod dashboard;
#[path = "../src/social.rs"]
mod social;
#[path = "../src/discovery.rs"]
mod discovery;
#[path = "../src/search.rs"]
mod search;
#[path = "../src/account.rs"]
mod account;
#[path = "../src/status.rs"]
mod status;

use account::{CharacterProfile, WalletPanel};
use dashboard::{DashboardAnatomy, DashboardColumnKind};
use discovery::{DiscoveryRows, GameCard};
use search::SearchPanel;
use social::{FeedItem, FriendEntry, GroupEntry, SocialPanel, SocialTab};
use status::{ConnectionState, Notification, NotificationKind, StatusBar};

// ---------------------------------------------------------------- CLI-08

#[test]
fn cli08_anatomy_has_three_named_columns_in_order() {
    let anatomy = DashboardAnatomy::default();
    assert!(anatomy.anatomy_renders());
    assert_eq!(anatomy.titles(), ["Library", "Store", "Social"]);
    let kinds: Vec<DashboardColumnKind> =
        anatomy.columns().iter().map(|column| column.kind).collect();
    assert_eq!(
        kinds,
        vec![
            DashboardColumnKind::Library,
            DashboardColumnKind::Discover,
            DashboardColumnKind::Account
        ]
    );
    // 980 logical px minimum: fits a 1024-wide window with margins.
    assert_eq!(anatomy.total_min_width(), 980);
}

// ---------------------------------------------------------------- CLI-09

fn feed() -> Vec<FeedItem> {
    vec![FeedItem {
        id: "f1".into(),
        handle: "ana".into(),
        body: "published Garden v2".into(),
    }]
}

fn friends() -> Vec<FriendEntry> {
    vec![
        FriendEntry { handle: "ana".into(), online: true },
        FriendEntry { handle: "bo".into(), online: false },
    ]
}

fn groups() -> Vec<GroupEntry> {
    vec![GroupEntry { name: "Bakers".into(), member_count: 12 }]
}

#[test]
fn cli09_empty_panel_is_not_bound() {
    let panel = SocialPanel::default();
    assert_eq!(panel.active_tab, SocialTab::Feed);
    assert_ne!(SocialTab::Friends, SocialTab::Groups);
    assert!(!panel.is_data_bound());
}

#[test]
fn cli09_bound_panel_reflects_payload() {
    let mut panel = SocialPanel::default();
    panel.bind(feed(), friends(), groups());
    assert!(panel.is_data_bound());
    assert_eq!(panel.feed[0].handle, "ana");
    assert_eq!(panel.online_friends().count(), 1);
    assert_eq!(panel.groups[0].member_count, 12);
}

#[test]
fn cli09_partial_payload_is_not_bound() {
    let mut panel = SocialPanel::default();
    panel.bind(feed(), Vec::new(), groups());
    assert!(!panel.is_data_bound());
}

// ---------------------------------------------------------------- CLI-10

fn card(id: &str, url: &str) -> GameCard {
    GameCard {
        game_id: id.into(),
        title: format!("Game {id}"),
        thumbnail_url: url.into(),
        tags: vec!["casual".into()],
        rating_percent: 92,
    }
}

fn tagged_card(id: &str, title: &str, tags: &[&str], rating_percent: u8) -> GameCard {
    GameCard {
        game_id: id.into(),
        title: title.into(),
        thumbnail_url: format!("https://cdn.poko.example/{id}.png"),
        tags: tags.iter().map(|tag| (*tag).into()).collect(),
        rating_percent,
    }
}

#[test]
fn cli10_rows_render_with_valid_cards() {
    let rows = DiscoveryRows::bind(
        vec![card("g1", "https://cdn.poko.example/g1.png")],
        vec![card("g2", "asset://thumbs/g2"), card("g3", "https://cdn.poko.example/g3.png")],
    );
    assert!(rows.cards_render());
    assert_eq!(rows.featured().len(), 1);
    assert_eq!(rows.popular().len(), 2);
    // Catalog order is preserved, never re-sorted by the client.
    assert_eq!(rows.popular()[0].game_id, "g2");
}

#[test]
fn cli10_rows_refuse_invalid_card() {
    let mut bad = card("g9", "http://insecure.example/g9.png");
    bad.rating_percent = 101;
    let rows = DiscoveryRows::bind(vec![card("g1", "https://x/1.png")], vec![bad]);
    assert!(!rows.cards_render());
    assert!(!DiscoveryRows::default().cards_render());
}

// ---------------------------------------------------------------- CLI-11

#[test]
fn cli11_balance_is_none_until_synced() {
    let panel = WalletPanel::new(CharacterProfile {
        display_name: "Ana".into(),
        level: 7,
        avatar_item_ids: vec!["hat_01".into()],
    });
    assert_eq!(panel.balance(), None);
    assert_eq!(panel.character().level, 7);
}

#[test]
fn cli11_balance_mirrors_ledger_and_detects_stale() {
    let mut panel = WalletPanel::new(CharacterProfile::default());
    panel.set_character(CharacterProfile { display_name: "Bo".into(), level: 2, avatar_item_ids: Vec::new() });
    assert_eq!(panel.character().display_name, "Bo");
    panel.sync_from_ledger(1_250, 41);
    assert_eq!(panel.balance(), Some(1_250));
    assert_eq!(panel.ledger_generation(), 41);
    assert!(!panel.is_stale(41));
    assert!(panel.is_stale(42));
    // A later sync overwrites wholesale; nothing accumulates client-side.
    panel.sync_from_ledger(900, 42);
    assert_eq!(panel.balance(), Some(900));
    assert!(!panel.is_stale(42));
}

// ---------------------------------------------------------------- CLI-12

#[test]
fn cli12_connection_and_build_shown() {
    let mut bar = StatusBar::default();
    assert!(!bar.connection_and_build_shown());
    assert_eq!(bar.connection(), ConnectionState::Offline);
    bar.set_connection(ConnectionState::Connecting);
    assert_eq!(bar.connection().label(), "Connecting");
    bar.set_connection(ConnectionState::Degraded);
    assert_eq!(bar.connection().label(), "Degraded");
    bar.set_connection(ConnectionState::Online);
    bar.set_build("0.4.1", "ae86826");
    assert!(bar.connection_and_build_shown());
    assert_eq!(bar.build_label().as_deref(), Some("0.4.1 (ae86826)"));
    assert_eq!(bar.connection().label(), "Online");
}

#[test]
fn cli12_notifications_dedupe_cap_and_dismiss() {
    let mut bar = StatusBar::default();
    let note = |id: &str| Notification {
        id: id.into(),
        kind: NotificationKind::Info,
        message: format!("note {id}"),
    };
    assert!(bar.push_notification(note("n1")));
    assert!(!bar.push_notification(note("n1")), "duplicate id refused");
    assert!(bar.push_notification(Notification {
        id: "success".into(),
        kind: NotificationKind::Success,
        message: "done".into(),
    }));
    assert!(bar.push_notification(Notification {
        id: "warn".into(),
        kind: NotificationKind::Warning,
        message: "careful".into(),
    }));
    assert!(!bar.push_notification(Notification {
        id: "".into(),
        kind: NotificationKind::Error,
        message: "x".into()
    }));
    for i in 2..=40 {
        bar.push_notification(note(&format!("n{i}")));
    }
    assert_eq!(bar.notifications().len(), StatusBar::MAX_NOTIFICATIONS);
    assert_eq!(bar.notifications().front().unwrap().id, "n9", "oldest numbered notification left");
    assert!(bar.dismiss_notification("n40"));
    assert!(!bar.dismiss_notification("n40"));
    assert_eq!(bar.notifications().len(), StatusBar::MAX_NOTIFICATIONS - 1);
}

// ---------------------------------------------------------------- CLI-13

#[test]
fn cli13_filters_by_query_tags_and_rating_without_reordering() {
    let catalog = vec![
        tagged_card("a", "Co-op Garden", &["co-op", "casual"], 88),
        tagged_card("b", "Co-op Garden Pro", &["co-op", "strategy"], 96),
        tagged_card("c", "Solo Garden", &["solo", "strategy"], 99),
        GameCard {
            game_id: "bad".into(),
            title: "Broken Garden".into(),
            thumbnail_url: "http://cdn.invalid/bad.png".into(),
            tags: vec!["co-op".into()],
            rating_percent: 97,
        },
    ];

    let mut panel = SearchPanel::default();
    assert!(panel.filters().is_empty());
    panel.set_query("garden");
    assert!(panel.add_tag("co-op"));
    assert!(!panel.add_tag("CO-OP"), "duplicate tag rejected");
    panel.set_min_rating(90);
    assert!(panel.run(&catalog));

    assert!(panel.tags_and_rating_filter());
    assert_eq!(panel.results().rejected_invalid(), 1);
    assert_eq!(panel.results().hits().iter().map(|card| card.game_id.as_str()).collect::<Vec<_>>(), vec!["b"]);
    assert!(!panel.results().is_empty());
    assert!(panel.remove_tag("Co-Op"));
    panel.clear();
    assert!(panel.filters().is_empty());
}

#[test]
fn cli13_invalid_rating_threshold_keeps_previous_results() {
    let catalog = vec![tagged_card("a", "Arcade", &["casual"], 91)];
    let mut panel = SearchPanel::default();
    assert!(panel.run(&catalog));
    assert_eq!(panel.results().hits().len(), 1);
    panel.set_min_rating(101);
    assert!(!panel.run(&catalog));
    assert_eq!(panel.results().hits().len(), 1, "bad filter leaves old results visible");
}
