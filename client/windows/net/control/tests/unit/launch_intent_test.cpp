// OD-3 D3: the deep-link contract and the pick decision. The handle is the
// Join handoff's only payload — these tests pin the parser's rules (they
// mirror the control plane's isValidWord/isValidHandle) and the rule that a
// handle launch never consults the catalog to pick a game.
#include "poko/client/control/launch_intent.hpp"

#include <iostream>
#include <string>

namespace {

int errors = 0;

void check(bool ok, const char* what) {
  if (ok) return;
  ++errors;
  std::cerr << "FAIL: " << what << "\n";
}

void check_parse(std::string_view uri, const std::string& want_word,
                 const std::string& want_handle, const char* what) {
  const auto parsed = poko::client::control::parse_poko_play_link(uri);
  if (!parsed) {
    ++errors;
    std::cerr << "FAIL: " << what << " (expected parse of \"" << uri << "\")\n";
    return;
  }
  check(parsed->word == want_word, what);
  check(parsed->handle == want_handle, what);
}

void check_reject(std::string_view uri, const char* what) {
  if (!poko::client::control::parse_poko_play_link(uri)) return;
  ++errors;
  std::cerr << "FAIL: " << what << " (expected rejection of \"" << uri << "\")\n";
}

// A valid handle: 64 lowercase hex chars (the server's >= 32 bytes rule).
const std::string kHandle(64, 'a');

}  // namespace

int main() {
  using namespace poko::client::control;

  // Words-only link: the legacy shape, no handle.
  check_parse("pokox://play/bakery", "bakery", "", "plain word link parses");
  check_parse("pokox://play/poko-bakery?", "poko-bakery", "",
              "trailing empty query tolerated");

  // The handoff shape: word plus handle.
  check_parse("pokox://play/bakery?handle=" + kHandle, "bakery", kHandle,
              "handle link parses");
  const std::string kLongHandle(80, 'f');
  check_parse("pokox://play/abc?not-the-handle=1&handle=" + kLongHandle, "abc",
              kLongHandle, "handle found among unknown params");

  // Word rules mirror the control plane: 3-24 chars of letters/digits or !?-_
  check_parse("pokox://play/abc", "abc", "", "minimum word length parses");
  check_parse("pokox://play/a-b_c!d_e", "a-b_c!d_e", "", "punctuation words parse");
  check_parse("pokox://play/%C3%A9cole", "école", "", "percent-encoded word decodes");
  check_reject("pokox://play/ab", "too-short word rejected");
  check_reject("pokox://play/0123456789012345678901234567890123456789",
               "too-long word rejected");
  check_reject("pokox://play/two words", "space rejected");
  check_reject("pokox://play/a/b", "slash in word rejected");
  check_reject("pokox://play/wo%2rd", "bad percent escape rejected");
  check_reject("pokox://play/", "empty word rejected");

  // Handle rules mirror the control plane: >= 64 lowercase hex chars.
  check_reject("pokox://play/bakery?handle=" + std::string(63, 'a'),
               "63-char handle rejected");
  check_reject("pokox://play/bakery?handle=" + std::string(64, 'A'),
               "uppercase handle rejected");
  check_reject("pokox://play/bakery?handle=xyz", "non-hex handle rejected");
  check_reject("pokox://play/bakery?handle=", "empty handle rejected");

  // Other schemes and paths never parse as a play link.
  check_reject("pokox://join/bakery", "join path rejected");
  check_reject("https://play/bakery", "wrong scheme rejected");
  check_reject("pokox://play", "pathless URI rejected");
  check_reject("", "empty URI rejected");

  // The pick decision — the spec's unit-test criterion: with a handle
  // present, no catalog-based game pick occurs; without one, the legacy
  // path is preserved.
  const LaunchIntent with_handle{"bakery", kHandle};
  const LaunchIntent without_handle{"bakery", ""};
  check(!picks_game_from_catalog(with_handle),
        "handle launch never picks the game from the catalog");
  check(picks_game_from_catalog(without_handle),
        "handleless launch keeps the legacy catalog pick");

  // Exchange failure states surface as the player-facing launch errors.
  check(std::string_view(exchange_failure_message("handle_expired_or_used"))
                .find("expired or was already used") != std::string_view::npos,
        "410 maps to the used-or-expired launch error");
  check(std::string_view(exchange_failure_message("uid_mismatch"))
                .find("different account") != std::string_view::npos,
        "403 uid mismatch maps to the account launch error");
  check(std::string_view(exchange_failure_message("word_mismatch"))
                .find("no longer matches") != std::string_view::npos,
        "403 word mismatch maps to the word launch error");
  check(exchange_failure_message("connection_refused") == nullptr,
        "unmapped errors fall back to the raw string");

  if (errors != 0) {
    std::cerr << errors << " launch_intent check(s) failed\n";
    return 1;
  }
  std::cout << "launch_intent_test: all checks passed\n";
  return 0;
}
