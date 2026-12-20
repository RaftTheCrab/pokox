#include "poko/client/net/game_transport.hpp"

#include <exception>

namespace poko::client::net {

bool GameTransport::verify_launch_ticket(const LaunchTicket& ticket,
                                         std::string_view expected_game_id,
                                         std::uint64_t now_epoch_s,
                                         std::span<const std::uint8_t> secret,
                                         std::string* error) noexcept {
  if (error) error->clear();
  try {
    const LaunchGate gate(std::vector<std::uint8_t>(secret.begin(), secret.end()));
    const LaunchError err =
        gate.verify(ticket, expected_game_id, ticket.word_key, now_epoch_s);
    if (err != LaunchError::none) {
      if (error) *error = launch_error_name(err);
      return false;
    }
    return true;
  } catch (...) {
    if (error) *error = "exception during ticket verification";
    return false;
  }
}

bool GameTransport::connect_and_join(const TransportEndpoint& endpoint,
                                     std::string_view id_token,
                                     std::string_view request_id,
                                     int timeout_ms) {
  disconnect();
  status_.last_error.clear();

  try {
    const std::uint16_t port = endpoint.ws_port != 0 ? endpoint.ws_port : endpoint.udp_port;
    ws_.connect(endpoint.host, port, timeout_ms);
    status_.connected = ws_.connected();
    status_.active_kind = TransportKind::websocket;

    // OD-1: SIGNIN carries the Firebase ID token; the host replies
    // "OK SIGNIN <uid>" or a generic "ERR ..." — an error reply is a failed
    // sign-in, never a pass-through to JOIN.
    const std::string signin_reply = ws_.sign_in(std::string(id_token), timeout_ms);
    if (signin_reply.rfind("OK SIGNIN ", 0) != 0) {
      status_.last_error = signin_reply.empty() ? "sign_in failed" : signin_reply;
      disconnect();
      return false;
    }

    const std::string join_reply = ws_.join(std::string(request_id), timeout_ms);
    if (join_reply.empty() || !ws_.joined()) {
      status_.last_error = ws_.last_error().empty() ? "join failed" : ws_.last_error();
      disconnect();
      return false;
    }

    status_.joined = true;
    status_.session_id = ws_.ticket().session_id;
    status_.server_tick = ws_.ticket().tick;
    return true;
  } catch (const std::exception& ex) {
    status_.last_error = ex.what();
    disconnect();
    return false;
  } catch (...) {
    status_.last_error = "unknown transport error";
    disconnect();
    return false;
  }
}

bool GameTransport::send_input(std::uint32_t field_id,
                               std::int64_t value,
                               int timeout_ms) {
  if (!status_.joined) return false;
  try {
    const std::string ack = ws_.send_input(field_id, value, timeout_ms);
    return !ack.empty();
  } catch (const std::exception& ex) {
    status_.last_error = ex.what();
    return false;
  }
}

std::string GameTransport::poll_snapshot(int timeout_ms) {
  if (!status_.connected) return {};
  try {
    return ws_.poll(timeout_ms);
  } catch (const std::exception& ex) {
    status_.last_error = ex.what();
    return {};
  }
}

void GameTransport::disconnect() {
  try {
    if (ws_.connected()) {
      if (ws_.joined()) {
        (void)ws_.send_leave(250);
      }
      ws_.close();
    }
  } catch (...) {
  }
  status_.connected = false;
  status_.joined = false;
  status_.active_kind = TransportKind::none;
  status_.session_id = 0;
}

}  // namespace poko::client::net
