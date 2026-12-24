// P1 TLS acceptance for the ws:// / wss:// URL grammar: scheme handling,
// default ports, explicit ports, paths, and the inputs the parser must
// refuse. Pure-function checks only — no sockets.
#include "poko/net/ws_url.hpp"

#include <cstdint>
#include <iostream>
#include <string>

namespace {

int errors = 0;

void check(bool ok, const std::string& what) {
  if (ok) return;
  ++errors;
  std::cerr << "FAIL: " << what << "\n";
}

void eq(const std::string& got, const std::string& want, const std::string& what) {
  if (got == want) return;
  ++errors;
  std::cerr << "FAIL: " << what << " (got \"" << got << "\", want \"" << want << "\")\n";
}

void eq_port(std::uint16_t got, std::uint16_t want, const std::string& what) {
  if (got == want) return;
  ++errors;
  std::cerr << "FAIL: " << what << " (got " << got << ", want " << want << ")\n";
}

void test_good_urls() {
  const auto plain = poko::net::ws_parse_url("ws://127.0.0.1:7778");
  check(plain.ok, "plain ws url parses: " + plain.reject_reason);
  check(!plain.secure, "ws:// is not secure");
  eq(plain.host, "127.0.0.1", "ws host");
  eq_port(plain.port, 7778, "ws explicit port");
  eq(plain.path, "/ws", "ws default path");

  const auto secure = poko::net::ws_parse_url("wss://raftthecrab-pokox.hf.space");
  check(secure.ok, "hosted wss url parses: " + secure.reject_reason);
  check(secure.secure, "wss:// is secure");
  eq(secure.host, "raftthecrab-pokox.hf.space", "wss host keeps its dots");
  eq_port(secure.port, 443, "wss defaults to port 443");

  const auto ws_default = poko::net::ws_parse_url("ws://localhost");
  check(ws_default.ok, "ws url without a port parses");
  eq_port(ws_default.port, 80, "ws defaults to port 80");

  const auto with_path = poko::net::ws_parse_url("wss://example.com/game/ws");
  check(with_path.ok, "wss url with a path parses");
  eq(with_path.path, "/game/ws", "wss path is kept verbatim");

  const auto with_port_path = poko::net::ws_parse_url("ws://localhost:9000/ws");
  check(with_port_path.ok, "ws url with port and path parses");
  eq_port(with_port_path.port, 9000, "ws port before the path");
  eq(with_port_path.path, "/ws", "ws path after the port");
}

void test_bad_urls() {
  struct Case {
    std::string url;
    std::string why;
  };
  const Case cases[] = {
      {"raftthecrab-pokox.hf.space", "missing scheme"},
      {"http://example.com", "non-ws scheme"},
      {"ws://", "empty authority"},
      {"wss://[::1]:443", "ipv6 literal"},
      {"ws://user@example.com", "userinfo"},
      {"ws://example.com:0", "port zero"},
      {"ws://example.com:99999", "port above 65535"},
      {"ws://example.com:port", "non-numeric port"},
      {"ws://example.com/ws?x=1", "query string"},
  };
  for (const Case& c : cases) {
    const auto parsed = poko::net::ws_parse_url(c.url);
    check(!parsed.ok, "refused: " + c.why + " [" + c.url + "]");
    check(!parsed.reject_reason.empty(), "refusal carries a reason: " + c.why);
  }
}

} // namespace

int main() {
  test_good_urls();
  test_bad_urls();
  if (errors == 0) std::cout << "ws_url_test: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
