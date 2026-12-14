#pragma once

#include <cstdint>
#include <string>
#include <string_view>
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

// Lightweight HTTP/1.1 client for the PokoX Control Plane (`backend/workers/control`).
class HttpControlClient {
 public:
  HttpControlClient(std::string host, std::uint16_t port)
      : host_(std::move(host)), port_(port) {}

  [[nodiscard]] HttpResponse request(std::string_view method,
                                     std::string_view path,
                                     std::string_view json_body = {},
                                     int timeout_ms = 3000) const;

  [[nodiscard]] bool sign_in(std::string_view handle,
                             std::string_view mode,
                             AuthSessionInfo& out,
                             std::string* error = nullptr) const;

  [[nodiscard]] bool fetch_catalog(std::vector<CatalogGameInfo>& out,
                                   std::string* error = nullptr) const;

  [[nodiscard]] bool matchmake(std::string_view game_id,
                               std::string_view word_key,
                               MatchmakeSlotInfo& out,
                               std::string* error = nullptr) const;

 private:
  std::string host_;
  std::uint16_t port_ = 8787;
};

}  // namespace poko::client::control
