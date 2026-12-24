#pragma once

#include "poko/client/control/session_client.hpp"
#include "poko/client/launch_gate.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace poko::client::net {

enum class TransportKind : std::uint8_t {
  none = 0,
  websocket = 1,
  udp = 2,
};

struct TransportEndpoint {
  std::string host = "127.0.0.1";
  std::uint16_t udp_port = 7777;
  std::uint16_t ws_port = 7778;
  TransportKind preferred = TransportKind::websocket;
};

struct TransportStatus {
  bool connected = false;
  bool joined = false;
  TransportKind active_kind = TransportKind::none;
  std::uint32_t session_id = 0;
  std::uint64_t server_tick = 0;
  std::string last_error;
};

// Unified client game-plane transport wrapper. Connects to `pokox_host` via
// WebSocket (`SessionClient`, DEMO-03) or UDP, validates the 30-second HMAC
// launch ticket (`LaunchTicket`), and pumps input/snapshot ticks.
class GameTransport {
 public:
  GameTransport() = default;
  ~GameTransport() { disconnect(); }

  GameTransport(const GameTransport&) = delete;
  GameTransport& operator=(const GameTransport&) = delete;

  // Validates the 30-second HMAC launch ticket before opening a socket.
  [[nodiscard]] bool verify_launch_ticket(const LaunchTicket& ticket,
                                          std::string_view expected_game_id,
                                          std::uint64_t now_epoch_s,
                                          std::span<const std::uint8_t> secret,
                                          std::string* error = nullptr) noexcept;

  // Connects to `endpoint` using WebSocket control/game transport and signs
  // in. `id_token` is the Firebase ID token the host's SIGNIN verifies
  // (OD-1) — the same token the control-plane sign-in presented.
  [[nodiscard]] bool connect_and_join(const TransportEndpoint& endpoint,
                                      std::string_view id_token,
                                      std::string_view request_id,
                                      int timeout_ms = 4000);

  [[nodiscard]] bool send_input(std::uint32_t field_id,
                                std::int64_t value,
                                int timeout_ms = 1000);

  // Polls for incoming SNAP payloads; returns latest snapshot text or empty.
  [[nodiscard]] std::string poll_snapshot(int timeout_ms = 0);

  void disconnect();

  [[nodiscard]] const TransportStatus& status() const noexcept { return status_; }

  // The JOIN ticket adopted by the last successful connect_and_join — the
  // session identity and per-client frame key (read-only view of the
  // underlying SessionClient's ticket).
  [[nodiscard]] const control::JoinTicket& ticket() const noexcept { return ws_.ticket(); }

 private:
  control::SessionClient ws_;
  TransportStatus status_{};
};

}  // namespace poko::client::net
