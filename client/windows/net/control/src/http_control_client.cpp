#include "poko/client/control/http_control_client.hpp"

#include "poko/foundation/json.hpp"
#include "poko/net/tcp_socket.hpp"

#include <cstdlib>
#include <string>

namespace poko::client::control {
namespace {

std::string json_escape(std::string_view s) {
  std::string out;
  out.reserve(s.size() + 4);
  for (char c : s) {
    if (c == '"' || c == '\\') out.push_back('\\');
    out.push_back(c);
  }
  return out;
}

std::string get_str(const poko::json::Value& obj, const char* key) {
  const auto* v = obj.get(key);
  if (v && v->is(poko::json::Value::Type::String)) return v->text;
  return {};
}

std::uint64_t get_u64(const poko::json::Value& obj, const char* key) {
  const auto* v = obj.get(key);
  if (v && v->is(poko::json::Value::Type::Number) && v->number >= 0.0) {
    return static_cast<std::uint64_t>(v->number);
  }
  return 0;
}

bool set_err(std::string* error, std::string msg) {
  if (error) *error = std::move(msg);
  return false;
}

bool parse_json_object(const std::string& body, poko::json::Value& out, std::string* error) {
  std::string parse_err;
  poko::json::Parser parser(body.data(), body.size());
  if (!parser.parse(&out, &parse_err)) {
    return set_err(error, parse_err.empty() ? "invalid JSON" : parse_err);
  }
  if (!out.is(poko::json::Value::Type::Object)) {
    return set_err(error, "expected JSON object");
  }
  return true;
}

}  // namespace

HttpResponse HttpControlClient::request(std::string_view method,
                                        std::string_view path,
                                        std::string_view json_body,
                                        int timeout_ms) const {
  HttpResponse resp;
  try {
    auto sock = net::tcp_connect(host_, port_, timeout_ms);
    std::string req;
    req.reserve(256 + json_body.size());
    req += method;
    req += ' ';
    req += path;
    req += " HTTP/1.1\r\nHost: ";
    req += host_;
    req += ':';
    req += std::to_string(port_);
    req += "\r\nConnection: close\r\n";
    if (!json_body.empty()) {
      req += "Content-Type: application/json\r\nContent-Length: ";
      req += std::to_string(json_body.size());
      req += "\r\n\r\n";
      req += json_body;
    } else {
      req += "\r\n";
    }

    sock.write_all(reinterpret_cast<const std::uint8_t*>(req.data()), req.size(), timeout_ms);

    std::string raw;
    std::uint8_t buf[4096];
    for (;;) {
      const int ready = sock.wait_readable(timeout_ms);
      if (ready <= 0) break;
      const auto r = sock.read_some(buf, sizeof(buf));
      if (r.bytes == 0) break;
      raw.append(reinterpret_cast<const char*>(buf), r.bytes);
    }

    const auto hdr_end = raw.find("\r\n\r\n");
    if (hdr_end == std::string::npos) {
      resp.error = "malformed HTTP response";
      return resp;
    }
    const auto sp1 = raw.find(' ');
    if (sp1 == std::string::npos || sp1 > hdr_end) {
      resp.error = "missing HTTP status";
      return resp;
    }
    resp.status_code = std::atoi(raw.c_str() + sp1 + 1);
    resp.body = raw.substr(hdr_end + 4);
    return resp;
  } catch (const std::exception& ex) {
    resp.error = ex.what();
    return resp;
  }
}

bool HttpControlClient::sign_in(std::string_view handle,
                                std::string_view mode,
                                AuthSessionInfo& out,
                                std::string* error) const {
  const std::string body =
      std::string("{\"handle\":\"") + json_escape(handle) +
      "\",\"mode\":\"" + json_escape(mode) + "\"}";
  const auto res = request("POST", "/v1/auth/session", body);
  if (!res.ok()) {
    return set_err(error, res.error.empty() ? res.body : res.error);
  }
  poko::json::Value root;
  if (!parse_json_object(res.body, root, error)) return false;

  out.user_id = get_str(root, "user_id");
  out.handle = get_str(root, "handle");
  out.trust = get_str(root, "trust");
  out.session_token = get_str(root, "session_token");
  out.expires_at = get_u64(root, "expires_at");
  return !out.user_id.empty() && !out.session_token.empty();
}

bool HttpControlClient::fetch_catalog(std::vector<CatalogGameInfo>& out,
                                      std::string* error) const {
  out.clear();
  const auto res = request("GET", "/v1/catalog");
  if (!res.ok()) {
    return set_err(error, res.error.empty() ? res.body : res.error);
  }
  poko::json::Value root;
  if (!parse_json_object(res.body, root, error)) return false;

  const auto* games_val = root.get("games");
  if (!games_val) return true;
  if (!games_val->is(poko::json::Value::Type::Array)) {
    return set_err(error, "games is not an array");
  }

  for (const auto& item : games_val->items) {
    if (!item.is(poko::json::Value::Type::Object)) continue;
    CatalogGameInfo info;
    info.game_id = get_str(item, "game_id");
    info.live_word = get_str(item, "live_word");
    info.word_key = get_str(item, "word_key");
    info.manifest_cid = get_str(item, "manifest_cid");
    if (!info.game_id.empty()) out.push_back(std::move(info));
  }
  return true;
}

bool HttpControlClient::matchmake(std::string_view game_id,
                                  std::string_view word_key,
                                  MatchmakeSlotInfo& out,
                                  std::string* error) const {
  const std::string body =
      std::string("{\"game_id\":\"") + json_escape(game_id) +
      "\",\"word_key\":\"" + json_escape(word_key) + "\"}";
  const auto res = request("POST", "/v1/matchmake", body);
  if (!res.ok()) {
    return set_err(error, res.error.empty() ? res.body : res.error);
  }
  poko::json::Value root;
  if (!parse_json_object(res.body, root, error)) return false;

  out.session_id = get_str(root, "session_id");
  out.slot_id = get_str(root, "slot_id");
  out.game_id = get_str(root, "game_id");
  out.word_key = get_str(root, "word_key");
  out.host_addr = get_str(root, "host_addr");
  out.udp_port = static_cast<std::uint16_t>(get_u64(root, "udp_port"));
  out.ws_port = static_cast<std::uint16_t>(get_u64(root, "ws_port"));
  out.issued_at = get_u64(root, "issued_at");
  out.expires_at = get_u64(root, "expires_at");
  out.mac_hex = get_str(root, "mac");
  return !out.session_id.empty() && out.ws_port != 0;
}

}  // namespace poko::client::control
