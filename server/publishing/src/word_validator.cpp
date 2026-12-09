#include "poko/publishing/word_validator.hpp"

#include "poko/publishing/glyph_table.hpp"

#include <algorithm>
#include <array>

namespace poko::publishing {
namespace {

// Minimal Unicode letter/digit classes covering the scripts exercised by the
// VER-01 goldens plus common ASCII, Latin-1 and CJK ranges. A code point not
// in a known letter/digit block and not in the allowed punctuation set is
// rejected; this is deliberately conservative rather than a full Unicode
// category table, matching the spec's intent (no emoji, no control chars, no
// parsing of the word for meaning).
bool is_allowed_punct(std::uint32_t cp) {
  return cp == '!' || cp == '?' || cp == '-' || cp == '_';
}

bool is_ascii_alnum(std::uint32_t cp) {
  return (cp >= '0' && cp <= '9') || (cp >= 'A' && cp <= 'Z') ||
         (cp >= 'a' && cp <= 'z');
}

bool in_range(std::uint32_t cp, std::uint32_t low, std::uint32_t high) {
  return cp >= low && cp <= high;
}

bool is_letter_or_digit(std::uint32_t cp) {
  if (is_ascii_alnum(cp)) return true;
  // Latin-1 Supplement letters (excludes × U+00D7 and ÷ U+00F7).
  if (in_range(cp, 0x00C0, 0x00D6) || in_range(cp, 0x00D8, 0x00F6) ||
      in_range(cp, 0x00F8, 0x00FF)) {
    return true;
  }
  if (in_range(cp, 0x0100, 0x024F)) return true;  // Latin Extended A/B
  if (in_range(cp, 0x0370, 0x03FF)) return true;  // Greek and Coptic
  if (in_range(cp, 0x0400, 0x04FF)) return true;  // Cyrillic
  if (in_range(cp, 0x0530, 0x058F)) return true;  // Armenian
  if (in_range(cp, 0x0590, 0x05FF)) return true;  // Hebrew
  if (in_range(cp, 0x0600, 0x06FF)) return true;  // Arabic
  if (in_range(cp, 0x0900, 0x097F)) return true;  // Devanagari
  if (in_range(cp, 0x3040, 0x30FF)) return true;  // Hiragana + Katakana
  if (in_range(cp, 0x3400, 0x4DBF)) return true;  // CJK Ext A
  if (in_range(cp, 0x4E00, 0x9FFF)) return true;  // CJK Unified
  if (in_range(cp, 0xAC00, 0xD7A3)) return true;  // Hangul syllables
  if (in_range(cp, 0xFF10, 0xFF19)) return true;  // Fullwidth digits
  return false;
}

WordError reject(WordError error) { return error; }

}  // namespace

std::string_view name(WordError error) {
  static constexpr std::array<std::string_view, 9> kNames{
      "none",     "empty",          "too_short",         "too_long",
      "invalid_utf8", "disallowed_char", "globally_reserved",
      "game_reserved", "duplicate_word",
  };
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(WordError error) {
  switch (error) {
    case WordError::none:
      return {};
    case WordError::empty:
      return "A version word cannot be empty.";
    case WordError::too_short:
      return "A version word needs at least 3 characters.";
    case WordError::too_long:
      return "A version word cannot be more than 24 characters.";
    case WordError::invalid_utf8:
      return "A version word must be valid UTF-8 text.";
    case WordError::disallowed_char:
      return "A version word may only use letters, digits, and ! ? - _";
    case WordError::globally_reserved:
      return "This word is reserved across all games.";
    case WordError::game_reserved:
      return "This word is reserved for this game.";
    case WordError::duplicate_word:
      return "This game already has a release with this word.";
  }
  return {"Unrecognised word error."};
}

bool WordReservationTable::add(WordReservation reservation) {
  if (reservation.word.empty()) return false;
  if (reservation.scope == "global") {
    if (!reservation.game_id.empty()) return false;
    if (global_words_.count(reservation.word) != 0) return false;
    global_words_.insert(reservation.word);
    return true;
  }
  if (reservation.scope == "game") {
    if (reservation.game_id.empty()) return false;
    auto& words = game_words_[reservation.game_id];
    if (words.count(reservation.word) != 0) return false;
    words.insert(reservation.word);
    return true;
  }
  return false;
}

bool WordReservationTable::is_globally_reserved(std::string_view word) const {
  return global_words_.count(std::string(word)) != 0;
}

bool WordReservationTable::is_reserved_for_game(std::string_view word,
                                                std::string_view game_id) const {
  const auto found = game_words_.find(std::string(game_id));
  if (found == game_words_.end()) return false;
  return found->second.count(std::string(word)) != 0;
}

WordReservationTable seed_reservation_table() {
  WordReservationTable table;
  // The seed row is a fixed valid global row, so add() cannot refuse it.
  (void)table.add(WordReservation{"publish", "global", "", "Reserved for first releases"});
  return table;
}

WordError validate_word(const WordValidationRequest& request,
                        const WordReservationTable& reservations,
                        const std::vector<std::string>& existing_words) {
  if (request.word.empty()) return reject(WordError::empty);

  const auto symbols = split_utf8_symbols(request.word);
  if (!symbols) return reject(WordError::invalid_utf8);
  if (symbols->size() < 3) return reject(WordError::too_short);
  if (symbols->size() > 24) return reject(WordError::too_long);

  for (const auto& symbol : *symbols) {
    if (!is_letter_or_digit(symbol.code_point) &&
        !is_allowed_punct(symbol.code_point)) {
      return reject(WordError::disallowed_char);
    }
  }

  // The first-release exception: a game's opening release may use a globally
  // reserved word (so the seeded "publish" row names first releases rather
  // than locking every game out of it). Later releases still honour it.
  if (!request.is_first_release &&
      reservations.is_globally_reserved(request.word)) {
    return reject(WordError::globally_reserved);
  }
  if (reservations.is_reserved_for_game(request.word, request.game_id)) {
    return reject(WordError::game_reserved);
  }

  const std::string word(request.word);
  if (std::find(existing_words.begin(), existing_words.end(), word) !=
      existing_words.end()) {
    return reject(WordError::duplicate_word);
  }

  return WordError::none;
}

}  // namespace poko::publishing
