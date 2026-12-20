#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace poko::client::control {

struct HttpResponse {
  int status_code = 0;
  std::string body;
  std::string error;
  [[nodiscard]] bool ok() const noexcept { return status_code >= 200 && status_code < 300; }
};

struct AuthSessionInfo {
  std::string user_id;
  std::string handle;
  std::string trust;
  std::string session_token;
  std::uint64_t expires_at = 0;
};

struct CatalogGameInfo {
  std::string game_id;
  std::string live_word;
  std::string word_key;
  std::string manifest_cid;
};

struct MatchmakeSlotInfo {
  std::string session_id;
  std::string slot_id;
  std::string game_id;
  std::string word_key;
  std::string host_addr;
  std::uint16_t udp_port = 0;
  std::uint16_t ws_port = 0;
  std::uint64_t issued_at = 0;
  std::uint64_t expires_at = 0;
  std::string mac_hex;
};

// OD-2 D1: what a Firebase Identity Toolkit REST sign-in needs. The client
// never mints credentials — it exchanges email/password for a Firebase ID
// token exactly as the portal does, then presents that token.
struct FirebaseCredentials {
  std::string api_key;
  std::string email;
  std::string password;
};

// Lightweight HTTP/1.1 client for the PokoX Control Plane (`backend/workers/control`).
class HttpControlClient {
 public:
  HttpControlClient(std::string host, std::uint16_t port)
      : host_(std::move(host)), port_(port) {}

  [[nodiscard]] HttpResponse request(std::string_view method,
                                     std::string_view path,
                                     std::string_view json_body = {},
                                     int timeout_ms = 3000,
                                     const std::vector<std::pair<std::string, std::string>>& extra_headers = {}) const;

  // OD-2 D1: sign-in presents a VERIFIED identity. The full flow exchanges
  // FirebaseCredentials for an ID token (Identity Toolkit REST, the portal's
  // pattern) and presents it to /v1/auth/session; the bare-handle mint is
  // gone. `handle` is the display name only — it confers no trust.
  [[nodiscard]] bool sign_in(const FirebaseCredentials& creds,
                             std::string_view handle,
                             AuthSessionInfo& out,
                             std::string* error = nullptr) const;

  // Presents a pre-obtained Firebase ID token: the portal-handoff path and
  // the test hook (the e2e harness mints tokens from the repo's published
  // test key). Same wire shape as sign_in.
  [[nodiscard]] bool sign_in_with_token(std::string_view id_token,
                                        std::string_view handle,
                                        AuthSessionInfo& out,
                                        std::string* error = nullptr) const;

  // Firebase Identity Toolkit REST exchange (accounts:signInWithPassword),
  // over the client's TLS transport with certificate validation on. Fails
  // closed: any transport, HTTP, or shape error is a returned false.
  [[nodiscard]] bool fetch_firebase_id_token(const FirebaseCredentials& creds,
                                             std::string& out_id_token,
                                             std::string* error = nullptr) const;

  [[nodiscard]] bool fetch_catalog(std::vector<CatalogGameInfo>& out,
                                   std::string* error = nullptr) const;

  // Matchmake is a player route: it carries the same Firebase ID token the
  // sign-in presented (match tier, per-identity).
  [[nodiscard]] bool matchmake(std::string_view game_id,
                               std::string_view word_key,
                               std::string_view id_token,
                               MatchmakeSlotInfo& out,
                               std::string* error = nullptr) const;

  // OD-3 D3: exchanges a portal-minted launch handle for the launch ticket
  // (Firebase/match tier — the same ID token sign-in presented). The handle
  // is single-use with a 60-second TTL server-side: a used, expired, or
  // unknown handle is 410; a different Firebase uid or word is 403. On
  // failure *error carries the control plane's error string
  // (handle_expired_or_used / uid_mismatch / word_mismatch) so the client
  // can surface the exact launch failure.
  [[nodiscard]] bool exchange_launch_ticket(std::string_view handle,
                                            std::string_view word,
                                            std::string_view id_token,
                                            MatchmakeSlotInfo& out,
                                            std::string* error = nullptr) const;

 private:
  std::string host_;
  std::uint16_t port_ = 8787;
};

}  // namespace poko::client::control
