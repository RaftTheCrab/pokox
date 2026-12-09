#include "poko/publishing/word_validator.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>
#include <vector>

using namespace poko::publishing;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "VER-02 failed: " << message << '\n';
    std::exit(1);
  }
}
}  // namespace

int main() {
  const auto reservations = seed_reservation_table();
  const std::vector<std::string> no_history;

  // Length and charset.
  check(validate_word({"ab", "g1", false}, reservations, no_history) ==
            WordError::too_short,
        "2 chars accepted");
  check(validate_word({std::string_view("x").substr(0, 0), "g1", false},
                       reservations, no_history) == WordError::empty,
        "empty word accepted");
  check(validate_word({"Secret@1", "g1", false}, reservations, no_history) ==
            WordError::disallowed_char,
        "@ accepted");
  check(validate_word({"SecretV1?", "g1", false}, reservations, no_history) ==
            WordError::none,
        "spec example SecretV1? rejected");
  check(validate_word({"Update!", "g1", false}, reservations, no_history) ==
            WordError::none,
        "spec example Update! rejected");
  check(validate_word({"WobblyMango", "g1", false}, reservations, no_history) ==
            WordError::none,
        "spec example WobblyMango rejected");

  // 24 code points exactly is allowed, 25 is not.
  const std::string ok24(24, 'a');
  const std::string over25(25, 'a');
  check(validate_word({ok24, "g1", false}, reservations, no_history) ==
            WordError::none,
        "24 chars rejected");
  check(validate_word({over25, "g1", false}, reservations, no_history) ==
            WordError::too_long,
        "25 chars accepted");

  // Global reservation and the first-release exception.
  check(validate_word({"publish", "g1", false}, reservations, no_history) ==
            WordError::globally_reserved,
        "publish accepted on a non-first release");
  check(validate_word({"publish", "g1", true}, reservations, no_history) ==
            WordError::none,
        "publish rejected on first release");

  // Game-scoped reservation.
  WordReservationTable table = seed_reservation_table();
  check(table.add(WordReservation{"TrademarkedName", "game", "g2", "legal"}),
        "game reservation insert failed");
  check(validate_word({"TrademarkedName", "g2", false}, table, no_history) ==
            WordError::game_reserved,
        "game-scoped reservation ignored");
  check(validate_word({"TrademarkedName", "g3", false}, table, no_history) ==
            WordError::none,
        "game-scoped reservation leaked to another game");

  // Per-game uniqueness.
  const std::vector<std::string> history{"WobblyMango"};
  check(validate_word({"WobblyMango", "g1", false}, reservations, history) ==
            WordError::duplicate_word,
        "duplicate word accepted");

  // Reservation table structural rules (schema CHECK / partial unique index).
  WordReservationTable malformed;
  check(!malformed.add(WordReservation{"x", "global", "g1", "bad"}),
        "global row with game_id accepted");
  check(!malformed.add(WordReservation{"x", "game", "", "bad"}),
        "game row with empty game_id accepted");
  check(malformed.add(WordReservation{"dup", "global", "", "first"}),
        "first global insert failed");
  check(!malformed.add(WordReservation{"dup", "global", "", "second"}),
        "duplicate global word accepted");

  std::cout << "VER-02 word validator and reservations passed\n";
}
