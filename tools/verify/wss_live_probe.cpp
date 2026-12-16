// P1 TLS acceptance: a real SessionClient connects over wss:// to the live
// hosted Space, signs in and joins — the end-to-end proof that the TLS
// transport, the URL parser and the mandatory certificate/hostname checks
// work against a real public endpoint. Run from the laptop:
//   wss_live_probe.exe [wss://raftthecrab-pokox.hf.space]
#include "poko/client/control/session_client.hpp"

#include <cstdint>
#include <iostream>
#include <string>

namespace {

int errors = 0;

void check(bool ok, const std::string& what) {
  if (ok) { std::cout << "PASS " << what << "\n"; return; }
  ++errors;
  std::cerr << "FAIL " << what << "\n";
}

void prefix(const std::string& got, const std::string& want, const std::string& what) {
  check(got.rfind(want, 0) == 0, what + " got=[" + got + "]");
}

} // namespace

int main(int argc, char** argv) {
  const std::string url =
      argc > 1 ? argv[1] : "wss://raftthecrab-pokox.hf.space";
  try {
    poko::client::control::SessionClient client;
    client.connect_url(url, 15000);
    check(client.connected(), "wss connect + upgrade: " + url);

    const std::string signin = client.sign_in("wss-probe-fb", 10000);
    prefix(signin, "OK SIGNIN ", "SIGNIN over wss");

    const std::string join = client.join("wss-probe-req-1", 10000);
    prefix(join, "OK JOIN ", "JOIN over wss");
    check(client.joined(), "session ticket adopted over wss");

    const std::string leave = client.send_leave(10000);
    check(leave == "OK LEAVE", "LEAVE over wss got=[" + leave + "]");
    client.close();
  } catch (const std::exception& e) {
    ++errors;
    std::cerr << "FAIL wss probe: " << e.what() << "\n";
  }
  if (errors == 0) std::cout << "wss_live_probe: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
