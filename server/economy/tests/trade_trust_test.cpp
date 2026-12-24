#include "poko/economy/trade_trust.hpp"

#include <cstdlib>
#include <iostream>
#include <string>
#include <string_view>
#include <vector>

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "EXC-08 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  using namespace poko::economy;

  const TraderRecord fresh;
  check(trade_trust_score(fresh) == kTradeTrustStart,
        "a new trader does not start neutral");
  check(trade_trust_band(fresh) == TradeTrustBand::standard,
        "a new trader is not in the standard band");

  TraderRecord veteran;
  veteran.settled_trades = 400;
  veteran.distinct_counterparties = 60;
  veteran.days_active = 400;
  check(trade_trust_score(veteran) == kTradeTrustMax,
        "clean volume does not reach the ceiling");
  check(trade_trust_band(veteran) == TradeTrustBand::established,
        "a clean veteran is not established");

  TraderRecord washed = veteran;
  washed.wash_flags = 1;
  check(trade_trust_score(washed) <= kTradeTrustWashCeiling,
        "clean volume outran a wash finding");
  check(trade_trust_band(washed) == TradeTrustBand::watch,
        "a wash finding must land in the watch band or below");

  TraderRecord suspended = veteran;
  suspended.moderation_suspended = true;
  check(trade_trust_score(suspended) == kTradeTrustMin,
        "a suspension did not force the floor");
  check(trade_trust_band(suspended) == TradeTrustBand::suspended,
        "a suspension did not show in the band");

  TraderRecord breached;
  breached.position_cap_breaches = 2;
  breached.lockup_violations = 2;
  check(trade_trust_score(breached) < trade_trust_score(fresh),
        "rule breaches did not lower the score");
  check(trade_trust_score(breached) >= kTradeTrustMin,
        "the score fell below the floor");

  TraderRecord garbage;
  garbage.settled_trades = -500;
  garbage.wash_flags = -3;
  check(trade_trust_score(garbage) == kTradeTrustStart,
        "negative counters moved the score");

  check(review_priority(fresh) == kTradeTrustMax - kTradeTrustStart,
        "priority is not the inverse of the score");
  check(review_priority(veteran) < review_priority(washed),
        "a flagged trader is not reviewed before a clean one");

  TradeTrustBook book;
  check(!book.set("", fresh), "an empty trader id was accepted");
  check(book.set("alice", veteran), "a veteran record was refused");
  check(book.set("bob", washed), "a flagged record was refused");
  check(book.set("carol", fresh), "a new record was refused");
  check(book.size() == 3, "the book did not hold three traders");
  check(book.find("dave") == nullptr, "an unknown trader was found");
  check(book.score_of("dave") == kTradeTrustStart,
        "an unknown trader is not neutral");

  const std::vector<std::string> queue = book.review_queue();
  check(queue.size() == 3, "the review queue lost a trader");
  check(queue[0] == "bob" && queue[1] == "carol" && queue[2] == "alice",
        "the review queue is not worst-score first");
  check(book.review_queue() == queue, "the review queue is not deterministic");

  check(!kTradeTrustGrantsPrivileges,
        "the trust score must not grant trading privileges");
  check(name(TradeTrustBand::watch) == "watch", "band names are wrong");

  std::cout << "EXC-08 trade trust score passed\n";
}
