#include "poko/mod/game_trust.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "MOD-10 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  using namespace poko::moderation;

  const GameModerationRecord fresh;
  check(game_trust_score(fresh) == kModTrustStart, "a new game is not neutral");
  check(game_trust_band(fresh) == GameTrustBand::normal, "a new game is not normal");
  check(detector_precision_percent(fresh) == 100,
        "no detector hits must read as full precision");

  GameModerationRecord clean;
  clean.days_published = 600;
  clean.cases_dismissed = 30;
  clean.player_hours_30d = 200'000;
  clean.reports_30d = 20;  // 0.1 per 1,000 hours
  check(report_rate(clean) == 0, "a tiny report rate did not round to zero");
  check(game_trust_score(clean) >= 80, "a clean old game is not trusted");
  check(game_trust_band(clean) == GameTrustBand::trusted, "band is not trusted");

  // Same reports, far fewer hours: the small game is scored down, the big
  // one is not, so popularity is not a penalty.
  GameModerationRecord small = clean;
  small.player_hours_30d = 1'000;
  check(report_rate(small) == 20, "report rate is not per 1,000 hours");
  check(game_trust_score(small) < game_trust_score(clean),
        "report pressure did not lower the small game");

  GameModerationRecord bad;
  bad.days_published = 10;
  bad.player_hours_30d = 500;
  bad.reports_30d = 40;
  bad.cases_upheld = 6;
  bad.detector_hits = 10;
  bad.detector_true = 9;
  check(game_trust_score(bad) < 25, "a repeatedly upheld game is not critical");
  check(game_trust_band(bad) == GameTrustBand::critical, "band is not critical");

  GameModerationRecord taken = clean;
  taken.takedowns = 2;
  check(game_trust_score(taken) < game_trust_score(clean) - 40,
        "takedowns did not weigh heavily");

  // A badly tuned detector pulls the score toward neutral, not down.
  GameModerationRecord noisy = bad;
  noisy.detector_true = 1;  // 10% precision
  check(detector_precision_percent(noisy) == 10, "precision is not 10%");
  check(game_trust_score(noisy) > game_trust_score(bad),
        "low detector precision did not soften the score");
  check(game_trust_score(noisy) <= kModTrustStart,
        "low precision pushed a bad game above neutral");

  GameModerationRecord garbage;
  garbage.reports_30d = -10;
  garbage.cases_upheld = -5;
  garbage.detector_hits = -1;
  check(game_trust_score(garbage) == kModTrustStart,
        "negative counters moved the score");

  GameModerationRecord over;
  over.detector_hits = 2;
  over.detector_true = 9;
  check(detector_precision_percent(over) == 100, "precision exceeded 100%");

  GameTrustBook book;
  check(!book.set("", fresh), "an empty game id was accepted");
  check(book.set("bakery", clean), "clean record refused");
  check(book.set("grief", bad), "bad record refused");
  check(book.set("newgame", fresh), "fresh record refused");
  check(book.find("nothing") == nullptr, "unknown game found");
  check(book.score_of("nothing") == kModTrustStart, "unknown game not neutral");

  const std::vector<std::string> order = book.dashboard_order();
  check(order.size() == 3, "dashboard order lost a game");
  check(order[0] == "grief" && order[1] == "newgame" && order[2] == "bakery",
        "dashboard order is not lowest trust first");
  check(book.dashboard_order() == order, "dashboard order is not deterministic");

  check(!kModTrustAutoActions, "the trust score must never act on its own");
  check(name(GameTrustBand::critical) == "critical", "band names are wrong");

  std::cout << "MOD-10 per-game trust score passed\n";
}
