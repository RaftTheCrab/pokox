// P1 TLS: parsing ws:// and wss:// endpoint URLs for the client. Pure
// functions only — no I/O — so the grammar has a unit-testable seam like
// ws_parse_request does. Only what the demo needs is accepted: scheme,
// host, optional port, optional path; no userinfo, no query, no IPv6
// literals (the transport is IPv4 today).
#ifndef POKO_NET_WS_URL_HPP
#define POKO_NET_WS_URL_HPP

#include <cstdint>
#include <string>

namespace poko::net {

struct WsUrl {
  bool ok = false;
  std::string reject_reason;
  bool secure = false;          // wss://
  std::string host;
  std::uint16_t port = 0;       // 443 for wss, 80 for ws when unspecified
  std::string path = "/ws";     // the request target; the host serves /ws
};

// Parses "ws://host[:port][/path]" or "wss://host[:port][/path]".
inline WsUrl ws_parse_url(const std::string& url) {
  WsUrl out;
  const auto scheme_end = url.find("://");
  if (scheme_end == std::string::npos) {
    out.reject_reason = "missing :// scheme separator";
    return out;
  }
  const std::string scheme = url.substr(0, scheme_end);
  std::string rest = url.substr(scheme_end + 3);
  if (scheme == "wss") {
    out.secure = true;
    out.port = 443;
  } else if (scheme == "ws") {
    out.port = 80;
  } else {
    out.reject_reason = "unsupported scheme " + scheme + " (use ws:// or wss://)";
    return out;
  }

  if (!rest.empty() && rest.front() == '[') {
    out.reject_reason = "IPv6 literals unsupported";
    return out;
  }
  const auto slash = rest.find('/');
  std::string authority = rest.substr(0, slash);
  if (slash != std::string::npos) {
    out.path = rest.substr(slash);
    if (out.path.find('?') != std::string::npos) {
      out.reject_reason = "query strings unsupported";
      return out;
    }
  }
  if (authority.empty()) {
    out.reject_reason = "empty host";
    return out;
  }
  if (authority.find('@') != std::string::npos) {
    out.reject_reason = "userinfo unsupported";
    return out;
  }
  const auto colon = authority.find(':');
  if (colon != std::string::npos) {
    out.host = authority.substr(0, colon);
    const std::string port_text = authority.substr(colon + 1);
    if (port_text.empty() || port_text.size() > 5 ||
        port_text.find_first_not_of("0123456789") != std::string::npos) {
      out.reject_reason = "invalid port " + port_text;
      return out;
    }
    const int parsed = std::stoi(port_text);
    if (parsed <= 0 || parsed > 65535) {
      out.reject_reason = "port out of range: " + port_text;
      return out;
    }
    out.port = static_cast<std::uint16_t>(parsed);
  } else {
    out.host = authority;
  }
  if (out.host.empty()) {
    out.reject_reason = "empty host";
    return out;
  }
  out.ok = true;
  return out;
}

} // namespace poko::net

#endif
