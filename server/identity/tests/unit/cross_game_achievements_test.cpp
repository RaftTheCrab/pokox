#include "poko/identity/cross_game_achievements.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "COM-08 failed: " << message << '\n';
    std::exit(1);
  }
}

poko::identity::AchievementEvent played(std::string player, std::string game,
                                        std::string event, std::uint64_t at) {
  poko::identity::AchievementEvent e;
  e.player = std::move(player);
  e.game_id = std::move(game);
  e.event_id = std::move(event);
  e.metric = poko::identity::CrossGameMetric::games_played;
  e.at = at;
  return e;
}
}  // namespace

int main() {
  using namespace poko::identity;
  CrossGameAchievementLedger ledger;

  check(ledger.record(played("", "g1", "e1", 1)).error == AchievementError::empty_player,
        "empty player accepted");
  check(ledger.record(played("p", "", "e1", 1)).error == AchievementError::empty_game,
        "empty game accepted");
  check(ledger.record(played("p", "g1", "", 1)).error == AchievementError::empty_event,
        "empty event accepted");
  check(ledger.players() == 0, "a refused event created a player");

  // Four distinct games: nothing yet. The fifth unlocks explorer_5.
  for (int i = 1; i <= 4; ++i) {
    const auto r = ledger.record(played("p", "g" + std::to_string(i), "s" + std::to_string(i), 10 + i));
    check(r.error == AchievementError::none && r.newly_unlocked.empty(),
          "unlocked before the threshold");
  }
  // The same game again, new event: still four distinct games.
  auto again = ledger.record(played("p", "g1", "s99", 20));
  check(again.error == AchievementError::none && again.newly_unlocked.empty(),
        "a repeat game counted as distinct");
  // The same event replayed: refused, nothing changes.
  auto replay = ledger.record(played("p", "g1", "s1", 21));
  check(replay.error == AchievementError::duplicate_event, "replayed event accepted");

  auto fifth = ledger.record(played("p", "g5", "s5", 30));
  check(fifth.error == AchievementError::none, "fifth game refused");
  check(fifth.newly_unlocked.size() == 1 && fifth.newly_unlocked[0] == "explorer_5",
        "explorer_5 did not unlock on the fifth distinct game");
  const PlayerProgress* p = ledger.find("p");
  check(p != nullptr && p->unlocks.size() == 1 && p->unlocks[0].at == 30,
        "unlock is not dated with the event time");

  // Prestige in three games: g1 and g5 are already played, so the distinct
  // game count stays 5 while games_prestiged climbs to 3.
  AchievementEvent pr;
  pr.player = "p"; pr.metric = CrossGameMetric::games_prestiged;
  pr.game_id = "g1"; pr.event_id = "pr1"; pr.at = 40;
  check(ledger.record(pr).newly_unlocked.empty(), "prestige unlocked early");
  pr.game_id = "g1"; pr.event_id = "pr1b"; pr.at = 41;  // second prestige, same game
  check(ledger.record(pr).newly_unlocked.empty(), "same-game prestige counted twice");
  pr.game_id = "g5"; pr.event_id = "pr2"; pr.at = 42;
  check(ledger.record(pr).newly_unlocked.empty(), "prestige unlocked at two");
  pr.game_id = "g2"; pr.event_id = "pr3"; pr.at = 43;
  auto third = ledger.record(pr);
  check(third.newly_unlocked.size() == 1 && third.newly_unlocked[0] == "prestige_3_games",
        "prestige_3_games did not unlock at three distinct games");
  check(p->value(CrossGameMetric::games_played) == 5, "prestige inflated games played");

  // Lifetime buns sum across games; negative amounts are refused.
  AchievementEvent buns;
  buns.player = "p"; buns.metric = CrossGameMetric::lifetime_buns;
  buns.game_id = "g1"; buns.event_id = "b1"; buns.amount = -5; buns.at = 50;
  check(ledger.record(buns).error == AchievementError::negative_amount,
        "negative buns accepted");
  buns.amount = 60'000;
  check(ledger.record(buns).newly_unlocked.empty(), "buns unlocked at 60k");
  buns.game_id = "g2"; buns.event_id = "b2"; buns.amount = 40'000; buns.at = 51;
  auto hundred = ledger.record(buns);
  check(hundred.newly_unlocked.size() == 1 && hundred.newly_unlocked[0] == "buns_100k_total",
        "buns_100k_total did not unlock at the summed threshold");
  check(p->lifetime_buns == 100'000, "lifetime buns did not sum across games");

  // Unlock order is preserved for the profile card and never duplicated.
  const auto badges = ledger.badges("p");
  check(badges.size() == 3 && badges[0] == "explorer_5" &&
            badges[1] == "prestige_3_games" && badges[2] == "buns_100k_total",
        "badge order is not unlock order");
  check(ledger.badges("nobody").empty(), "unknown player has badges");

  // Another player is independent.
  check(ledger.record(played("q", "g1", "q1", 60)).error == AchievementError::none,
        "second player refused");
  check(ledger.find("q")->unlocks.empty(), "second player inherited unlocks");
  check(ledger.players() == 2, "player count wrong");

  check(!kAchievementAwardsPokoins, "achievements must never pay Pokoins");
  check(name(CrossGameMetric::games_played) == "games_played", "metric names wrong");

  std::cout << "COM-08 cross-game achievements passed\n";
}
