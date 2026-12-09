// VER-02: word charset/length rules and reservation lookup (docs/plan/08).
// A version word is never a hash, number or semver: this module only checks
// the rules the spec gives meaning to, never the word's contents.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace poko::publishing {

enum class WordError : std::uint8_t {
  none,
  empty,
  too_short,        // under 3 Unicode code points
  too_long,         // over 24 Unicode code points
  invalid_utf8,     // malformed UTF-8
  disallowed_char,  // not a Unicode letter, digit or one of ! ? - _
  globally_reserved,
  game_reserved,
  duplicate_word,   // already a release word for this game
};

[[nodiscard]] std::string_view name(WordError error);
[[nodiscard]] std::string_view studio_explanation(WordError error);

struct WordReservation {
  std::string word;
  std::string scope;  // "global" or "game"
  std::string game_id;  // empty for scope == "global"
  std::string reason;
};

// Mirrors backend/storage/d1/schema/0001_word_reservations.sql locally, so
// Studio and tests can validate without a live D1 connection.
class WordReservationTable {
 public:
  // Matches the table's CHECK and partial unique index: a global row must
  // have an empty game_id and there can be only one per word; a game-scoped
  // row needs a non-empty game_id and is unique per (word, game_id).
  [[nodiscard]] bool add(WordReservation reservation);

  [[nodiscard]] bool is_globally_reserved(std::string_view word) const;
  [[nodiscard]] bool is_reserved_for_game(std::string_view word,
                                         std::string_view game_id) const;

 private:
  std::unordered_set<std::string> global_words_;
  std::unordered_map<std::string, std::unordered_set<std::string>> game_words_;  // game_id -> words
};

// The seeded row from 0001_word_reservations.sql: "publish" reserved
// globally, reason "Reserved for first releases". Bypassed only by the
// first-release exception in validate_word below.
[[nodiscard]] WordReservationTable seed_reservation_table();

struct WordValidationRequest {
  std::string_view word;
  std::string_view game_id;
  bool is_first_release{false};  // previous_word empty, i.e. the game's opening release
};

// Checks charset and length, then reservation and per-game uniqueness.
// existing_words is the game's current release words (ReleaseRegistry::history
// callers already have this list); pass an empty span for a new game.
[[nodiscard]] WordError validate_word(const WordValidationRequest& request,
                                      const WordReservationTable& reservations,
                                      const std::vector<std::string>& existing_words);

}  // namespace poko::publishing
