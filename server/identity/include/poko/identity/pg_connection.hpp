// P2: Postgres connection-string parsing. Supports the libpq URI form
// (postgres://user:pass@host:port/db?sslmode=require) and the keyword/value
// form (host=... user=...). One source of truth for every knob the wire
// client needs; values are never logged by the caller.
#ifndef POKO_IDENTITY_PG_CONNECTION_HPP
#define POKO_IDENTITY_PG_CONNECTION_HPP

#include <cstdint>
#include <stdexcept>
#include <string>

namespace poko::identity {

struct PgConnectionInfo {
  std::string host;
  std::uint16_t port = 5432;
  std::string user;
  std::string password;
  std::string database;
  // Raw value of the libpq `options` connection parameter (e.g.
  // "-c search_path=portal"), forwarded verbatim in the startup packet;
  // empty pins nothing. Accepted explicitly so the DSN can carry
  // server-side GUC settings (OD-7 P2); every other unknown key is still
  // rejected.
  std::string options;
  // require (default) wraps the connection in TLS via poko::net::TlsSocket;
  // disable speaks plaintext for local scratch servers. libpq's default is
  // "prefer"; this client has no silent fallback, so the safe mode wins.
  std::string sslmode = "require";
};

// RFC 3986 percent-decoding; '+' is NOT a space in the userinfo/path.
inline std::string pg_uri_decode(const std::string& s) {
  std::string out;
  out.reserve(s.size());
  for (std::size_t i = 0; i < s.size(); ++i) {
    if (s[i] == '%' && i + 2 < s.size()) {
      const auto hex = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
      };
      const int hi = hex(s[i + 1]);
      const int lo = hex(s[i + 2]);
      if (hi >= 0 && lo >= 0) {
        out.push_back(static_cast<char>((hi << 4) | lo));
        i += 2;
        continue;
      }
    }
    out.push_back(s[i]);
  }
  return out;
}

inline PgConnectionInfo parse_pg_connection_string(const std::string& text) {
  if (text.empty()) throw std::invalid_argument("postgres: connection string is empty");

  const auto port_of = [](const std::string& digits) {
    if (digits.find_first_not_of("0123456789") != std::string::npos || digits.size() > 5 ||
        digits.empty())
      throw std::invalid_argument("postgres: invalid port in connection string");
    const long value = std::stol(digits);
    if (value < 1 || value > 65535)
      throw std::invalid_argument("postgres: port out of range");
    return static_cast<std::uint16_t>(value);
  };

  PgConnectionInfo info;

  const bool is_uri = text.rfind("postgres://", 0) == 0 || text.rfind("postgresql://", 0) == 0;
  if (is_uri) {
    std::size_t pos = text.find("://") + 3;
    const std::size_t query_at = text.find('?', pos);
    const std::string authority_path =
        text.substr(pos, query_at == std::string::npos ? std::string::npos : query_at - pos);

    std::string authority = authority_path;
    std::string database;
    const std::size_t slash = authority_path.find('/');
    if (slash != std::string::npos) {
      authority = authority_path.substr(0, slash);
      database = authority_path.substr(slash + 1);
    }
    if (!database.empty()) info.database = pg_uri_decode(database);

    // userinfo ends at the last '@'; the password may contain ':'.
    std::string hostport = authority;
    const std::size_t at = authority.rfind('@');
    if (at != std::string::npos) {
      hostport = authority.substr(at + 1);
      const std::string userinfo = authority.substr(0, at);
      const std::size_t colon = userinfo.find(':');
      if (colon == std::string::npos) {
        info.user = pg_uri_decode(userinfo);
      } else {
        info.user = pg_uri_decode(userinfo.substr(0, colon));
        info.password = pg_uri_decode(userinfo.substr(colon + 1));
      }
    }

    if (hostport.empty()) throw std::invalid_argument("postgres: connection string has no host");
    if (hostport[0] == '[') { // [::1]:5432 form
      const std::size_t close = hostport.find(']');
      if (close == std::string::npos) throw std::invalid_argument("postgres: unterminated IPv6 host");
      info.host = hostport.substr(1, close - 1);
      if (close + 2 < hostport.size() && hostport[close + 1] == ':')
        info.port = port_of(hostport.substr(close + 2));
    } else {
      const std::size_t colon = hostport.rfind(':');
      if (colon == std::string::npos) {
        info.host = hostport;
      } else {
        info.host = hostport.substr(0, colon);
        info.port = port_of(hostport.substr(colon + 1));
      }
    }
    if (info.host.empty()) throw std::invalid_argument("postgres: connection string has no host");

    if (query_at != std::string::npos) {
      std::size_t i = query_at + 1;
      while (i < text.size()) {
        const std::size_t amp = text.find('&', i);
        const std::string item =
            text.substr(i, amp == std::string::npos ? std::string::npos : amp - i);
        const std::size_t eq = item.find('=');
        const std::string key = eq == std::string::npos ? item : item.substr(0, eq);
        const std::string value =
            eq == std::string::npos ? "" : pg_uri_decode(item.substr(eq + 1));
        if (key == "sslmode") info.sslmode = value;
        else if (key == "options") info.options = value;
        else throw std::invalid_argument("postgres: unsupported connection parameter '" + key + "'");
        if (amp == std::string::npos) break;
        i = amp + 1;
      }
    }
  } else {
    // keyword/value form: space-separated key=value; values may be quoted.
    std::size_t i = 0;
    auto skip_ws = [&] {
      while (i < text.size() && (text[i] == ' ' || text[i] == '\t')) ++i;
    };
    while (true) {
      skip_ws();
      if (i >= text.size()) break;
      const std::size_t eq = text.find('=', i);
      if (eq == std::string::npos)
        throw std::invalid_argument("postgres: connection string is not key=value");
      const std::string key = text.substr(i, eq - i);
      i = eq + 1;
      skip_ws();
      std::string value;
      if (i < text.size() && text[i] == '\'') {
        ++i;
        while (i < text.size() && text[i] != '\'') {
          if (text[i] == '\\' && i + 1 < text.size()) ++i; // \' or \\ escape
          value.push_back(text[i]);
          ++i;
        }
        if (i >= text.size()) throw std::invalid_argument("postgres: unterminated quoted value");
        ++i;
      } else {
        const std::size_t end = text.find_first_of(" \t", i);
        value = text.substr(i, end == std::string::npos ? std::string::npos : end - i);
        i = end == std::string::npos ? text.size() : end;
      }
      if (key == "host") info.host = value;
      else if (key == "port") info.port = port_of(value);
      else if (key == "user") info.user = value;
      else if (key == "password") info.password = value;
      else if (key == "dbname" || key == "database") info.database = value;
      else if (key == "sslmode") info.sslmode = value;
      else if (key == "options") info.options = value;
      else throw std::invalid_argument("postgres: unsupported connection parameter '" + key + "'");
    }
    if (info.host.empty()) throw std::invalid_argument("postgres: connection string has no host");
  }

  if (info.sslmode != "require" && info.sslmode != "disable" && info.sslmode != "verify-full")
    throw std::invalid_argument("postgres: sslmode must be disable, require or verify-full, got '" +
                                info.sslmode + "'");
  return info;
}

} // namespace poko::identity

#endif
