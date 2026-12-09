#include "poko/studio/revenue_dashboard.hpp"

#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "STU-11 failed: " << message << '\n';
    std::exit(1);
  }
}

poko::studio::RevenueEvent ev(std::string tx, std::string game, std::uint64_t at,
                              std::int64_t gross,
                              poko::studio::RevenueSource source =
                                  poko::studio::RevenueSource::asset_sale) {
  poko::studio::RevenueEvent e;
  e.tx_id = std::move(tx);
  e.game_id = std::move(game);
  e.settled_at = at;
  e.gross = gross;
  e.source = source;
  return e;
}
}  // namespace

int main() {
  using namespace poko::studio;

  static_assert(!kRevenueDashboardWritesLedger, "dashboard must stay a projection");

  // Split identity across small and awkward amounts.
  for (std::int64_t gross : {1, 2, 3, 7, 19, 99, 100, 101, 12'345, 1'000'000'007}) {
    const RevenueSplit s = split_revenue(gross);
    check(s.developer + s.platform == gross, "split does not conserve gross");
    check(s.developer == (gross * 85) / 100, "developer share is not floor(85%)");
    check(s.platform >= (gross * 15) / 100, "platform did not absorb remainder");
  }
  check(split_revenue(0).gross == 0 && split_revenue(-5).gross == 0,
        "non-positive gross produced a split");
  check(split_revenue(100).developer == 85 && split_revenue(100).platform == 15,
        "100 did not split 85/15");
  check(split_revenue(7).developer == 5 && split_revenue(7).platform == 2,
        "7 did not floor to 5/2");

  check(week_start_of(0) == 0, "epoch is not a week start");
  check(week_start_of(kSecondsPerWeek - 1) == 0, "end of first week moved");
  check(week_start_of(kSecondsPerWeek) == kSecondsPerWeek, "second week start wrong");

  RevenueDashboard dash;
  check(dash.record(ev("", "g-1", 10, 100)) == RevenueError::empty_tx_id,
        "empty tx accepted");
  check(dash.record(ev("t-0", "", 10, 100)) == RevenueError::empty_game,
        "empty game accepted");
  check(dash.record(ev("t-0", "g-1", 10, 0)) == RevenueError::non_positive_gross,
        "zero gross accepted");
  check(dash.record(ev("t-0", "g-1", 10, -3)) == RevenueError::non_positive_gross,
        "negative gross accepted");
  check(dash.transactions() == 0, "a refused event was stored");

  const std::uint64_t w0 = 0;
  const std::uint64_t w1 = kSecondsPerWeek;
  const std::uint64_t w2 = 2 * kSecondsPerWeek;
  const std::uint64_t w3 = 3 * kSecondsPerWeek;

  check(dash.record(ev("t-1", "g-1", w0 + 5, 100)) == RevenueError::none, "t-1 refused");
  check(dash.record(ev("t-1", "g-1", w0 + 5, 100)) == RevenueError::duplicate_tx,
        "replayed tx counted twice");
  check(dash.record(ev("t-1", "g-2", w1, 50)) == RevenueError::duplicate_tx,
        "same tx id under another game accepted");
  check(dash.transactions() == 1, "transaction count wrong after duplicate");

  check(dash.record(ev("t-2", "g-1", w0 + 600, 7)) == RevenueError::none, "t-2 refused");
  check(dash.record(ev("t-3", "g-1", w1 + 1, 1000, RevenueSource::mute_library)) ==
            RevenueError::none,
        "t-3 refused");
  check(dash.record(ev("t-4", "g-1", w3, 300, RevenueSource::supporter_key)) ==
            RevenueError::none,
        "t-4 refused");
  check(dash.record(ev("t-5", "g-2", w2, 40)) == RevenueError::none, "t-5 refused");

  const auto games = dash.games();
  check(games.size() == 2 && games[0] == "g-1" && games[1] == "g-2",
        "game list is not sorted and complete");

  const auto weekly = dash.weekly("g-1");
  check(weekly.size() == 3, "g-1 should have three revenue weeks");
  check(weekly[0].week_start == w0 && weekly[0].gross == 107 &&
            weekly[0].developer == 85 + 5 && weekly[0].platform == 15 + 2 &&
            weekly[0].transactions == 2,
        "week 0 aggregate wrong (splits must be applied per transaction)");
  check(weekly[1].week_start == w1 && weekly[1].gross == 1000 &&
            weekly[1].developer == 850 && weekly[1].platform == 150,
        "week 1 aggregate wrong");
  check(weekly[2].week_start == w3 && weekly[2].gross == 300 &&
            weekly[2].developer == 255 && weekly[2].platform == 45,
        "week 3 aggregate wrong");
  check(dash.weekly("nope").empty(), "unknown game has rows");

  check(dash.gross_by_source("g-1", RevenueSource::asset_sale) == 107,
        "asset_sale source total wrong");
  check(dash.gross_by_source("g-1", RevenueSource::mute_library) == 1000,
        "mute_library source total wrong");
  check(dash.gross_by_source("g-1", RevenueSource::other) == 0,
        "unused source is not zero");

  const GameSummary s = dash.summary("g-1", w3 + 10);
  check(s.lifetime_gross == 1407 && s.lifetime_developer == 1195 &&
            s.lifetime_platform == 212 && s.transactions == 4,
        "lifetime summary wrong");
  check(s.lifetime_developer + s.lifetime_platform == s.lifetime_gross,
        "lifetime split does not conserve");
  check(s.best_week && s.best_week->week_start == w1, "best week is not week 1");
  // Trailing four weeks ending at w3: w0(90) + w1(850) + w2(0) + w3(255) = 1195 / 4.
  check(s.trailing_developer_avg == 1195 / 4, "trailing average wrong");
  // Ending at w1: only w0 and w1 exist before epoch underflow guard.
  check(dash.summary("g-1", w1).trailing_developer_avg == (90 + 850) / 4,
        "trailing average near epoch wrong");
  check(dash.summary("nope", w3).lifetime_gross == 0 &&
            !dash.summary("nope", w3).best_week,
        "unknown game summary is not empty");

  const std::string csv = dash.csv("g-2");
  check(csv == "week_start,gross,developer,platform,transactions\n" +
                   std::to_string(w2) + ",40,34,6,1\n",
        "csv export is not deterministic");

  check(dash.conserved(), "stored rows violate the split identity");
  check(name(RevenueSource::mute_library) == "mute_library" &&
            name(RevenueError::duplicate_tx) == "duplicate_tx",
        "enum names wrong");

  std::cout << "STU-11 revenue dashboard passed\n";
}
