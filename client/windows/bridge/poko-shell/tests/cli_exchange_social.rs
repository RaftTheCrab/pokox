//! EXC-07, CLI-14, CLI-15, CLI-16 acceptance tests.
//!
//! Pulled in by path until lib.rs re-exports these modules.

#[path = "../src/discovery.rs"]
mod discovery;
#[path = "../src/exchange.rs"]
mod exchange;
#[path = "../src/referral.rs"]
mod referral;
#[path = "../src/profile.rs"]
mod profile;
#[path = "../src/treasury.rs"]
mod treasury;

use discovery::GameCard;
use exchange::{ExchangePanel, OrderRow, TickerDirection, TickerEntry};
use profile::{Badge, ProfileCard};
use referral::ReferralPanel;
use treasury::{TreasuryEntry, TreasuryPanel};

// ---------------------------------------------------------------- EXC-07

fn entry(game: &str, price_milli: i64, at: u64) -> TickerEntry {
    TickerEntry { game_id: game.into(), price_milli, observed_at: at }
}

fn order(id: &str, game: &str, shares: i64, price_milli: i64) -> OrderRow {
    OrderRow {
        listing_id: id.into(),
        seller: "seller".into(),
        game_id: game.into(),
        shares,
        price_per_share_milli: price_milli,
        active: true,
    }
}

#[test]
fn exc07_ticker_and_orders_render() {
    let mut panel = ExchangePanel::default();
    assert!(!panel.ticker_and_orders_render());

    panel.set_selected_game("bakery");
    panel.push_ticker(entry("bakery", 1_200, 1_000));
    panel.push_ticker(entry("bakery", 1_300, 1_001));

    // Newest entry is at index 0.
    assert_eq!(panel.ticker()[0].price_milli, 1_300);
    assert_eq!(panel.ticker()[0].direction_vs(1_200), TickerDirection::Up);
    assert_eq!(panel.ticker()[1].direction_vs(1_300), TickerDirection::Down);

    panel.set_orders(vec![
        order("L1", "bakery", 10, 1_300),
        order("L2", "bakery", 5, 1_250),
    ]);
    assert!(panel.ticker_and_orders_render());
    assert_eq!(panel.orders().len(), 2);
    assert_eq!(panel.orders()[0].price_whole(), 1);
}

#[test]
fn exc07_invalid_orders_filtered_out() {
    let mut panel = ExchangePanel::default();
    panel.set_selected_game("bakery");
    panel.push_ticker(entry("bakery", 500, 1));
    panel.set_orders(vec![
        order("ok", "bakery", 1, 1_000),
        OrderRow {
            listing_id: "bad".into(),
            seller: "s".into(),
            game_id: "bakery".into(),
            shares: 0,
            price_per_share_milli: 1_000,
            active: true,
        },
    ]);
    assert_eq!(panel.orders().len(), 1, "zero-share row filtered");
    assert!(panel.ticker_and_orders_render());
}

#[test]
fn exc07_ticker_capped() {
    let mut panel = ExchangePanel::default();
    panel.set_selected_game("g");
    for i in 0..200u64 {
        panel.push_ticker(entry("g", i as i64, i));
    }
    assert_eq!(panel.ticker().len(), ExchangePanel::MAX_TICKER_ENTRIES);
    // Newest is first.
    assert_eq!(panel.ticker()[0].price_milli, 199);
}

// ---------------------------------------------------------------- CLI-14

#[test]
fn cli14_referral_link_shareable_and_claim_counts() {
    let mut panel = ReferralPanel::default();
    assert!(!panel.is_shareable());
    assert!(!panel.set_token(""));
    assert!(!panel.is_shareable());

    assert!(panel.set_token("abc123"));
    assert!(panel.is_shareable());
    let link = panel.link().unwrap();
    assert_eq!(link.url, "https://poko.gg/join?ref=abc123");
    assert!(link.is_shareable());

    panel.record_claim("ana");
    panel.record_claim("bo");
    panel.record_claim("ana"); // duplicate
    assert_eq!(panel.claim_count(), 2);
    assert!(panel.has_claimed("ana"));
    assert!(!panel.has_claimed("unknown"));
}

// ---------------------------------------------------------------- CLI-15

#[test]
fn cli15_profile_card_displayable_with_badges() {
    let badges = vec![
        Badge { id: "early_adopter".into(), label: "Early Adopter".into(), description: "Joined in the beta.".into() },
        Badge { id: "top_dev".into(), label: "Top Dev".into(), description: "Published 10 games.".into() },
    ];
    let card = ProfileCard::from_server("ana", 12, "2025-03-14", badges, true).unwrap();
    assert!(card.is_displayable());
    assert!(card.has_badge("early_adopter"));
    assert!(!card.has_badge("unknown"));
    assert!(card.is_own_profile);

    // Blank handle is refused.
    assert!(ProfileCard::from_server("", 1, "2025-01-01", vec![], false).is_none());
}

#[test]
fn cli15_badge_cap_and_undisplayable_badge_fails() {
    let many: Vec<Badge> = (0..30)
        .map(|i| Badge { id: format!("b{i}"), label: format!("Badge {i}"), description: String::new() })
        .collect();
    let card = ProfileCard::from_server("bo", 1, "2026-01-01", many, false).unwrap();
    assert_eq!(card.badges.len(), ProfileCard::MAX_BADGES);
    assert!(card.is_displayable());

    let bad_badges = vec![Badge { id: "".into(), label: "no id".into(), description: String::new() }];
    let broken = ProfileCard::from_server("cx", 2, "2026-01-01", bad_badges, false).unwrap();
    assert!(!broken.is_displayable());
}

// ---------------------------------------------------------------- CLI-16

#[test]
fn cli16_treasury_mirrors_ledger_read_only() {
    let mut panel = TreasuryPanel::new("Bakers Guild");
    assert_eq!(panel.balance(), None);
    assert!(!panel.is_displayable());

    panel.sync_from_ledger(5_000, 7);
    assert_eq!(panel.balance(), Some(5_000));
    assert!(!panel.is_stale(7));
    assert!(panel.is_stale(8));

    let entry = TreasuryEntry { tx_id: "t1".into(), delta_pokoins: 500, description: "Event prize".into() };
    assert!(panel.push_recent(entry));
    assert_eq!(panel.recent().len(), 1);
    assert_eq!(panel.recent()[0].delta_pokoins, 500);
    assert!(panel.is_displayable());

    // Invalid entries are rejected.
    let bad = TreasuryEntry { tx_id: "".into(), delta_pokoins: 100, description: "no id".into() };
    assert!(!panel.push_recent(bad));
    assert_eq!(panel.recent().len(), 1);
}

#[test]
fn cli16_treasury_cap_and_newest_first() {
    let mut panel = TreasuryPanel::new("Bakers Guild");
    panel.sync_from_ledger(0, 1);
    for i in 0..60u64 {
        panel.push_recent(TreasuryEntry {
            tx_id: format!("t{i}"),
            delta_pokoins: i as i64,
            description: format!("entry {i}"),
        });
    }
    assert_eq!(panel.recent().len(), TreasuryPanel::MAX_RECENT);
    // Most recent pushed last, so it is now first.
    assert_eq!(panel.recent()[0].tx_id, "t59");
}

// Keep the unused GameCard import quiet until the catalog tests move here.
#[allow(dead_code)]
fn _use_game_card(_: GameCard) {}
