#pragma once

// OD-3 D3: the client half of the Join handoff. The portal deep link —
// `pokox://play/{word}?handle={hex}` — carries the word the player clicked
// and, when the portal minted a launch ticket, the single-use opaque handle
// to exchange for it. The handle itself carries no secrets (spec-16 rule);
// it is a key into the control plane's 60-second ticket store, nothing more.
//
// Pure parsing and decision logic — no I/O. The example client and the e2e
// probe sit on top of it; the unit tests pin the word/handle contract here
// so the wire rules cannot drift from the portal and control plane.

#include <optional>
#include <string>
#include <string_view>

namespace poko::client::control {

struct LaunchIntent {
  std::string word;
  std::string handle;  // empty: the link carried no handle (legacy path)

  [[nodiscard]] bool has_handle() const noexcept { return !handle.empty(); }
};

// The control plane's word rule (server.ts isValidWord, the portal's
// protocol.ts WORD_PATTERN): 3-24 characters of Unicode letters/digits or
// '!'/'?'/'-'/'_'. std::regex has no portable Unicode property classes, so
// non-ASCII bytes pass here — this is a device-side fail-fast only; the
// control plane re-validates authoritatively at exchange.
[[nodiscard]] inline bool is_plausible_game_word(std::string_view word) {
  if (word.size() < 3 || word.size() > 24) return false;
  for (const char c : word) {
    const auto u = static_cast<unsigned char>(c);
    if (u >= 0x80) continue;  // UTF-8 byte: letter/digit candidate
    const bool ok = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') ||
                    (c >= 'a' && c <= 'z') || c == '!' || c == '?' || c == '-' ||
                    c == '_';
    if (!ok) return false;
  }
  return true;
}

// Handles are at least 32 bytes of lowercase hex — the control plane's
// isValidHandle rule, mirrored so a malformed link fails on the device
// instead of at the exchange.
[[nodiscard]] inline bool is_valid_launch_handle(std::string_view handle) {
  if (handle.size() < 64) return false;
  for (const char c : handle) {
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
    if (!hex) return false;
  }
  return true;
}

namespace launch_detail {

// Decodes the portal's encodeURIComponent word. Returns false on a truncated
// or non-hex escape rather than passing garbled bytes downstream.
[[nodiscard]] inline bool decode_percent(std::string_view in, std::string& out) {
  const auto nibble = [](char c) -> int {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
  };
  out.clear();
  out.reserve(in.size());
  for (std::size_t i = 0; i < in.size(); ++i) {
    if (in[i] != '%') {
      out.push_back(in[i]);
      continue;
    }
    if (i + 2 >= in.size()) return false;
    const int hi = nibble(in[i + 1]);
    const int lo = nibble(in[i + 2]);
    if (hi < 0 || lo < 0) return false;
    out.push_back(static_cast<char>((hi << 4) | lo));
    i += 2;
  }
  return true;
}

}  // namespace launch_detail

// Parses `pokox://play/{word}` or `pokox://play/{word}?handle={hex}`.
// nullopt on any other scheme, path shape, or word, and on a present-but-
// invalid handle — a broken link must fail loudly, never silently lose the
// handoff and join the wrong game. Unknown query parameters are tolerated
// (forward compatibility); an absent handle falls back to the legacy path.
[[nodiscard]] inline std::optional<LaunchIntent> parse_poko_play_link(
    std::string_view uri) {
  constexpr std::string_view kPrefix = "pokox://play/";
  if (uri.rfind(kPrefix, 0) != 0) return std::nullopt;
  const std::string_view rest = uri.substr(kPrefix.size());
  if (rest.empty()) return std::nullopt;

  LaunchIntent intent;
  const std::size_t query_at = rest.find('?');
  if (!launch_detail::decode_percent(rest.substr(0, query_at), intent.word)) {
    return std::nullopt;
  }
  if (!is_plausible_game_word(intent.word)) return std::nullopt;

  if (query_at != std::string_view::npos) {
    std::string_view query = rest.substr(query_at + 1);
    while (!query.empty()) {
      const std::string_view param = query.substr(0, query.find('&'));
      const std::size_t eq = param.find('=');
      if (eq != std::string_view::npos && param.substr(0, eq) == "handle") {
        intent.handle = std::string(param.substr(eq + 1));
        if (!is_valid_launch_handle(intent.handle)) return std::nullopt;
      }
      if (param.size() + 1 >= query.size()) break;
      query = query.substr(param.size() + 1);
    }
  }
  return intent;
}

// OD-3 D3: a handle launch never consults the catalog to pick a game — the
// handle already binds the session to the game the player clicked. Without
// a handle the legacy path (catalog, then the first row) is preserved.
[[nodiscard]] inline bool picks_game_from_catalog(const LaunchIntent& intent) {
  return !intent.has_handle();
}

// Maps a control-plane exchange failure (the route's `error` string) to the
// launch error the player sees. Returns nullptr when the failure has no
// player-facing wording; the caller falls back to the raw error string.
[[nodiscard]] inline const char* exchange_failure_message(
    std::string_view control_error) {
  if (control_error == "handle_expired_or_used") {
    return "This play link has expired or was already used. Go back to the "
           "portal and press Play again.";
  }
  if (control_error == "uid_mismatch") {
    return "This play link was issued to a different account. Sign in with "
           "the account that pressed Play.";
  }
  if (control_error == "word_mismatch") {
    return "This play link no longer matches the game it was issued for.";
  }
  return nullptr;
}

}  // namespace poko::client::control
