// DEMO-01: the runnable PokoX server host (Dec 22 milestone).
//
//   pokox_host [--port N] [--ws-port N] [--tick-hz N] [--slots N]
//              [--schema file.pkb] [--secret S]
//              [--firebase-project P] [--firebase-certs file]
//
// --secret (or $POKO_TICKET_SECRET) is required: the HMAC ticket signer
// fails closed on an empty secret, and the host refuses to start without
// one. Ctrl+C stops the loop cleanly.
//
// Two transports, one protocol machine (spec 06): UDP datagrams and the
// DEMO-03 WebSocket listener both feed HostServer, so a client picks whichever
// its network allows. This file only owns sockets, timing and logging.
#include "poko/host/host.hpp"
#include "poko/host/host_stats.hpp"
#include "poko/host/ws_host.hpp"

#if defined(POKO_WITH_OPENSSL)
#include "poko/identity/firebase_rsa.hpp"
#endif

#include "poko/net/tcp_socket.hpp"
#include "poko/net/udp_echo.hpp"

#include <algorithm>
#include <chrono>
#include <csignal>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>

// P3 D1: the real presence pusher. It rides the same plain-HTTP worker path
// as the slot heartbeat below; a failed push is dropped (the next transition
// or the 20 s refresh re-sends the current state).
//
// OD-2 D1: both control-plane pushes present the service token derived from
// the shared ticket secret (the same value the launch-ticket signer uses).
// A push without it is answered 401 and dropped here — presence is
// best-effort, but registration failure is logged by the caller.
class ControlPresencePusher final : public poko::host::PresencePusher {
public:
  ControlPresencePusher(std::string control_host, std::uint16_t control_port, std::string service_token)
      : control_host_(std::move(control_host)), control_port_(control_port), service_token_(std::move(service_token)) {}

  void push(const poko::host::PresenceEvent& event) noexcept override {
    try {
      post_presence(event);
    } catch (...) {
      // Presence is best-effort: the worker's TTL table expires stale rows,
      // and the next transition or refresh re-sends the truth.
    }
  }

private:
  void post_presence(const poko::host::PresenceEvent& event) {
    auto sock = poko::net::tcp_connect(control_host_, control_port_, 1000);
    std::string body = "{\"user_id\":\"" + event.user_id + "\",\"state\":\"" + event.state +
                       "\",\"game_id\":\"" + event.game_id +
                       "\",\"slot_id\":" + std::to_string(event.slot_id) + "}";
    const std::string req =
        "POST /v1/presence HTTP/1.1\r\nHost: " + control_host_ + ":" +
        std::to_string(control_port_) +
        "\r\nx-pokox-service-token: " + service_token_ +
        "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
        std::to_string(body.size()) + "\r\n\r\n" + body;
    sock.write_all(reinterpret_cast<const std::uint8_t*>(req.data()), req.size(), 1000);
    std::uint8_t buf[256];
    if (sock.wait_readable(1000) > 0) (void)sock.read_some(buf, sizeof(buf));
  }

  std::string control_host_;
  std::uint16_t control_port_ = 0;
  std::string service_token_;
};

namespace {

volatile std::sig_atomic_t g_stop = 0;
void on_signal(int) { g_stop = 1; }

// P6 D1: per-second line budgets for the two hot-path log streams. A flood
// costs a bounded number of writes; everything over budget is summarized
// when the interval rolls instead of printed per event.
inline constexpr std::uint32_t kDatagramLogBudget = 64;
inline constexpr std::uint32_t kWsLogBudget = 16;
inline constexpr std::uint32_t kDefaultStatsIntervalSec = 30;

// OD-2 D1: the control-plane service token — HMAC-SHA256 over the same fixed
// domain string the control plane's auth.ts uses, keyed by the shared ticket
// secret. Must match deriveServiceToken() byte for byte.
std::string control_plane_service_token(const std::string& ticket_secret) {
  const std::string domain = "pokox-control-plane v1";
  const auto mac = poko::net::hmac_sha256(
      std::vector<std::uint8_t>(ticket_secret.begin(), ticket_secret.end()),
      reinterpret_cast<const std::uint8_t*>(domain.data()), domain.size());
  std::string hex;
  hex.reserve(mac.size() * 2);
  static const char* kHex = "0123456789abcdef";
  for (const std::uint8_t b : mac) {
    hex.push_back(kHex[b >> 4]);
    hex.push_back(kHex[b & 0x0f]);
  }
  return hex;
}

std::string trim(const std::string& s) {
  std::size_t b = s.find_first_not_of(" \t\r\n");
  if (b == std::string::npos) return {};
  std::size_t e = s.find_last_not_of(" \t\r\n");
  return s.substr(b, e - b + 1);
}

std::uint64_t elapsed_ms_since(const std::chrono::steady_clock::time_point& t0) {
  return static_cast<std::uint64_t>(
      std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count());
}

bool register_slot_with_control(const std::string& control_host,
                                std::uint16_t control_port,
                                const std::string& service_token,
                                const std::string& slot_id,
                                const std::string& game_id,
                                std::uint16_t udp_port,
                                std::uint16_t ws_port) noexcept {
  if (control_host.empty() || control_port == 0) return false;
  try {
    auto sock = poko::net::tcp_connect(control_host, control_port, 1000);
    const std::string body =
        std::string("{\"slot_id\":\"") + slot_id +
        "\",\"game_id\":\"" + game_id +
        "\",\"udp_port\":" + std::to_string(udp_port) +
        ",\"ws_port\":" + std::to_string(ws_port) + "}";
    const std::string req =
        "POST /v1/slots/register HTTP/1.1\r\nHost: " + control_host + ":" +
        std::to_string(control_port) +
        "\r\nx-pokox-service-token: " + service_token +
        "\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
        std::to_string(body.size()) + "\r\n\r\n" + body;
    sock.write_all(reinterpret_cast<const std::uint8_t*>(req.data()), req.size(), 1000);
    std::uint8_t buf[256];
    if (sock.wait_readable(1000) > 0) {
      const auto r = sock.read_some(buf, sizeof(buf));
      return r.bytes > 0;
    }
    return false;
  } catch (...) {
    return false;
  }
}

// HostServer construction opens the account store; a Postgres store
// (POKO_PG_CONNECTION set) fails fast here when the database is unreachable,
// instead of serving sign-ins that cannot persist.
poko::host::HostServer make_host_or_exit(poko::host::HostConfig cfg) {
  try {
    return poko::host::HostServer(std::move(cfg));
  } catch (const std::exception& e) {
    std::cerr << "error: host startup failed: " << e.what() << "\n";
    std::exit(2);
  }
}

} // namespace

int main(int argc, char** argv) {
  poko::host::HostConfig cfg;
  std::string schema_path;
  std::string rule_path;
  std::string certs_path;

  std::uint16_t port = 7777;
  std::uint16_t ws_port = 7778; // 0 disables the WebSocket listener
  std::string control_host;
  std::uint16_t control_port = 0;
  std::string slot_id = "slot_local_1";
  std::uint32_t stats_interval_sec = kDefaultStatsIntervalSec; // P6 D1: 0 disables the snapshot line
  bool standalone = false; // local host: no control plane, so no launch tickets
  bool launch_ticket_flag = false; // --require-launch-ticket given explicitly
  for (int i = 1; i < argc; ++i) {
    const std::string arg = argv[i];
    const auto next = [&]() -> std::string {
      return i + 1 < argc ? std::string(argv[++i]) : std::string();
    };
    if (arg == "--port") {
      const std::string v = next();
      if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos || v.size() > 5) {
        std::cerr << "--port needs a numeric value\n";
        return 2;
      }
      port = static_cast<std::uint16_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--ws-port") {
      const std::string v = next();
      if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos || v.size() > 5) {
        std::cerr << "--ws-port needs a numeric value (0 disables)\n";
        return 2;
      }
      ws_port = static_cast<std::uint16_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--tick-hz") {
      const std::string v = next();
      if (v.empty()) { std::cerr << "--tick-hz needs a value\n"; return 2; }
      cfg.tick_hz = std::strtoul(v.c_str(), nullptr, 10);
      if (cfg.tick_hz == 0) { std::cerr << "--tick-hz must be >= 1\n"; return 2; }
    } else if (arg == "--slots") {
      const std::string v = next();
      if (v.empty()) { std::cerr << "--slots needs a value\n"; return 2; }
      cfg.platform_slots = std::strtoul(v.c_str(), nullptr, 10);
    } else if (arg == "--schema") {
      schema_path = next();
      if (schema_path.empty()) { std::cerr << "--schema needs a path\n"; return 2; }
    } else if (arg == "--rule") {
      rule_path = next();
      if (rule_path.empty()) { std::cerr << "--rule needs a path\n"; return 2; }
    } else if (arg == "--secret") {
      cfg.ticket_secret = next();
    } else if (arg == "--firebase-project") {
      cfg.firebase_project_id = next();
    } else if (arg == "--firebase-certs") {
      certs_path = next();
      if (certs_path.empty()) { std::cerr << "--firebase-certs needs a path\n"; return 2; }
    } else if (arg == "--sign-in-max-failures") {
      const std::string v = next();
      if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos) {
        std::cerr << "--sign-in-max-failures needs a numeric value\n"; return 2;
      }
      cfg.sign_in_max_failures = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--sign-in-window-sec") {
      const std::string v = next();
      if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos) {
        std::cerr << "--sign-in-window-sec needs a numeric value\n"; return 2;
      }
      cfg.sign_in_window_sec = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--sign-in-cooldown-sec") {
      const std::string v = next();
      if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos) {
        std::cerr << "--sign-in-cooldown-sec needs a numeric value\n"; return 2;
      }
      cfg.sign_in_cooldown_sec = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--sign-in-ip-cap") {
      const std::string v = next();
      // OD-2 D2-b: "off" is the one way to disable the per-IP level; a
      // number sets the ceiling. Unset never means disabled.
      if (v == "off") {
        cfg.sign_in_ip_max_failures = 0;
      } else if (!v.empty() && v.find_first_not_of("0123456789") == std::string::npos) {
        cfg.sign_in_ip_max_failures = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
      } else {
        std::cerr << "--sign-in-ip-cap needs a number or 'off'\n"; return 2;
      }
    } else if (arg == "--control-host") {
      control_host = next();
    } else if (arg == "--control-port") {
      const std::string v = next();
      control_port = static_cast<std::uint16_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--slot-id") {
      slot_id = next();
    } else if (arg == "--stats-interval-sec") {
      const std::string v = next();
      if (v.empty() || v.find_first_not_of("0123456789") != std::string::npos) {
        std::cerr << "--stats-interval-sec needs a numeric value (0 disables the snapshot line)\n";
        return 2;
      }
      stats_interval_sec = static_cast<std::uint32_t>(std::strtoul(v.c_str(), nullptr, 10));
    } else if (arg == "--require-launch-ticket") {
      launch_ticket_flag = true;
    } else if (arg == "--standalone") {
      standalone = true;
    } else if (arg == "--help" || arg == "-h") {
      std::cout << "usage: pokox_host [--port N] [--ws-port N] [--tick-hz N] [--slots N]"
                   " [--schema file] [--rule file] [--secret S] [--firebase-project P] [--firebase-certs file]"
                   " [--sign-in-max-failures N] [--sign-in-window-sec N] [--sign-in-cooldown-sec N]"
                   " [--sign-in-ip-cap N|off] [--standalone]"
                   " [--stats-interval-sec N]"
                   "   (secret falls back to $POKO_TICKET_SECRET, project to $POKO_FIREBASE_PROJECT_ID;"
                   " the sign-in cap knobs to $POKO_SIGN_IN_MAX_FAILURES / $POKO_SIGN_IN_WINDOW_SEC /"
                   " $POKO_SIGN_IN_COOLDOWN_SEC / $POKO_SIGN_IN_IP_CAP;"
                   " --ws-port 0 disables the WebSocket listener)\n";
      return 0;
    } else {
      std::cerr << "unknown argument: " << arg << "\n";
      return 2;
    }
  }

  if (cfg.ticket_secret.empty()) {
#ifdef _MSC_VER
    char* env = nullptr;
    std::size_t env_len = 0;
    if (_dupenv_s(&env, &env_len, "POKO_TICKET_SECRET") == 0 && env) {
      cfg.ticket_secret = env;
      std::free(env);
    }
#else
    if (const char* env = std::getenv("POKO_TICKET_SECRET")) cfg.ticket_secret = env;
#endif
  }
  if (cfg.ticket_secret.empty()) {
    std::cerr << "error: no ticket secret. Pass --secret S or set $POKO_TICKET_SECRET "
                 "(the signer fails closed without one).\n";
    return 2;
  }

  // OD-1 D1: verified SIGNIN. The Firebase project id comes from
  // --firebase-project or $POKO_FIREBASE_PROJECT_ID; when it is unset the
  // host starts but refuses every SIGNIN (fail closed), because there is no
  // unverified fallback to fall back to.
  if (cfg.firebase_project_id.empty()) {
#ifdef _MSC_VER
    char* env = nullptr;
    std::size_t env_len = 0;
    if (_dupenv_s(&env, &env_len, "POKO_FIREBASE_PROJECT_ID") == 0 && env) {
      cfg.firebase_project_id = env;
      std::free(env);
    }
#else
    if (const char* env = std::getenv("POKO_FIREBASE_PROJECT_ID")) cfg.firebase_project_id = env;
#endif
  }
  // OD-2 D2: the SIGNIN cap knobs mirror from $POKO_ environment variables
  // the same way --firebase-project does. The config fields carry nonzero
  // defaults, so an operator who sets nothing still gets the caps; only an
  // explicit "off" (flag or env) disables the per-IP level.
  auto env_or_flag = [&](std::uint32_t& value, const char* name, std::uint32_t flag_default) {
    if (value == flag_default) {
#ifdef _MSC_VER
      char* env = nullptr;
      std::size_t env_len = 0;
      if (_dupenv_s(&env, &env_len, name) == 0 && env) {
        value = static_cast<std::uint32_t>(std::strtoul(env, nullptr, 10));
        std::free(env);
      }
#else
      if (const char* env = std::getenv(name)) value = static_cast<std::uint32_t>(std::strtoul(env, nullptr, 10));
#endif
    }
  };
  const std::uint32_t kDefaultIpCap = 30;
  env_or_flag(cfg.sign_in_max_failures, "POKO_SIGN_IN_MAX_FAILURES", 5);
  env_or_flag(cfg.sign_in_window_sec, "POKO_SIGN_IN_WINDOW_SEC", 300);
  env_or_flag(cfg.sign_in_cooldown_sec, "POKO_SIGN_IN_COOLDOWN_SEC", 900);
  env_or_flag(stats_interval_sec, "POKO_STATS_INTERVAL_SEC", kDefaultStatsIntervalSec);
  // The IP level distinguishes "off" from a number, so its env mirror is
  // parsed separately (an explicit "off"/"0" disables the level).
  if (cfg.sign_in_ip_max_failures == kDefaultIpCap) {
#ifdef _MSC_VER
    char* env = nullptr;
    std::size_t env_len = 0;
    if (_dupenv_s(&env, &env_len, "POKO_SIGN_IN_IP_CAP") == 0 && env) {
      if (std::string(env) == "off") cfg.sign_in_ip_max_failures = 0;
      else cfg.sign_in_ip_max_failures = static_cast<std::uint32_t>(std::strtoul(env, nullptr, 10));
      std::free(env);
    }
#else
    if (const char* env = std::getenv("POKO_SIGN_IN_IP_CAP")) {
      if (std::string(env) == "off") cfg.sign_in_ip_max_failures = 0;
      else cfg.sign_in_ip_max_failures = static_cast<std::uint32_t>(std::strtoul(env, nullptr, 10));
    }
#endif
  }

  // Tokens carry unix exp/iat (and the cert cache ages in unix time), which
  // the tick-derived session clock does not know about — inject the real one.
  cfg.unix_now = [] {
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch())
        .count();
  };
  // P6 D3 (P0-6): the production host requires launch tickets by default so
  // a JOIN cannot seat a session without a control-plane ticket. Local hosts
  // opt out with --standalone or $POKO_REQUIRE_LAUNCH_TICKET=0; an explicit
  // --require-launch-ticket wins over both.
  cfg.require_launch_ticket = true;
  if (const char* env = std::getenv("POKO_REQUIRE_LAUNCH_TICKET")) {
    const std::string v(env);
    if (v == "0" || v == "false") cfg.require_launch_ticket = false;
    else if (v == "1" || v == "true") cfg.require_launch_ticket = true;
  }
  if (standalone) cfg.require_launch_ticket = false;
  if (launch_ticket_flag) cfg.require_launch_ticket = true;
#if defined(POKO_WITH_OPENSSL)
  if (!cfg.firebase_project_id.empty()) {
    if (certs_path.empty()) {
      // Production: Google's rotating signing keys over verified TLS.
      cfg.rsa_verify = poko::identity::OpenSslRsaVerify(poko::identity::fetch_google_certs_https, cfg.unix_now);
    } else {
      // Test/offline override: the same metadata document from a local file
      // (the e2e test hands the spawned host its issuer's public key).
      cfg.rsa_verify = poko::identity::OpenSslRsaVerify(
          [certs_path](poko::identity::CertMap& out) {
            std::ifstream in(certs_path, std::ios::binary);
            if (!in) return false;
            std::stringstream ss;
            ss << in.rdbuf();
            return poko::identity::parse_cert_map_json(ss.str(), out);
          },
          cfg.unix_now);
    }
  }
#else
  if (!cfg.firebase_project_id.empty()) {
    std::cerr << "warning: SIGNIN disabled - this build has no OpenSSL (POKO_WITH_OPENSSL=OFF), so no token "
                 "can be verified; every sign-in fails closed\n";
  }
#endif

  if (!schema_path.empty()) {
    std::ifstream in(schema_path, std::ios::binary);
    if (!in) { std::cerr << "error: cannot read " << schema_path << "\n"; return 2; }
    std::stringstream ss;
    ss << in.rdbuf();
    if (const auto err = poko::authority::load_pkb_schema(ss.str(), cfg.schema); err.code != poko::authority::PkbLoadError::Code::none) {
      std::cerr << "error: schema load failed: " << err.detail << "\n";
      return 2;
    }
  } else if (const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
             err.code != poko::authority::PkbLoadError::Code::none) {
    std::cerr << "error: built-in demo schema is invalid: " << err.detail << "\n";
    return 2;
  }

  if (!rule_path.empty()) {
    std::ifstream rin(rule_path, std::ios::binary);
    if (!rin) { std::cerr << "error: cannot read rule " << rule_path << "\n"; return 2; }
    std::stringstream rss;
    rss << rin.rdbuf();
    cfg.rule_source = rss.str();
  }

  poko::host::HostServer host = make_host_or_exit(std::move(cfg));
  // P3 D1: presence pushes ride the same control-plane path as the slot
  // heartbeat; without a control plane there is nothing to push to.
  // OD-2 D1: both pushes present the service token derived from the ticket
  // secret the host already holds.
  const std::string service_token = control_plane_service_token(host.config().ticket_secret);
  ControlPresencePusher presence_pusher(control_host, control_port, service_token);
  if (!control_host.empty() && control_port != 0) host.set_presence_pusher(&presence_pusher);
  if (!host.config().rule_source.empty() && !host.rule_loaded()) {
    std::cerr << "error: Mute rule compile failed: " << host.rule_error() << "\n";
    return 2;
  }
  for (std::uint32_t i = 1; i <= std::min<std::uint32_t>(host.config().platform_slots,
                                                         poko::matchmaker::SlotRegistry::kPlatformSlotsPerGame);
       ++i) {
    [[maybe_unused]] const auto added = host.add_slot(i, 0); // a failed slot is reported by its absence
  }

  std::signal(SIGINT, on_signal);
  std::signal(SIGTERM, on_signal);

  const auto& schema = host.config().schema;
  std::cout << "pokox host: game=" << schema.game_id << " version=" << host.config().game_version
            << " port=" << port << " tick_hz=" << host.config().tick_hz
            << " slots=" << host.config().platform_slots << " fields=" << schema.fields.size() << "\n";
  std::cout << "pokox host: account store: " << host.account_store_name() << "\n";
  std::cout << "pokox host: sign-in: "
            << (!host.config().firebase_project_id.empty() && host.config().rsa_verify
                    ? "verified Firebase ID tokens (project " + host.config().firebase_project_id + ")"
                    : std::string("DISABLED - every SIGNIN fails closed (configure --firebase-project / $POKO_FIREBASE_PROJECT_ID)"))
            << "\n";
  // P6 D3: surface the launch-ticket mode so an operator can tell the seat
  // gate is active.
  std::cout << "pokox host: launch tickets: "
            << (host.config().require_launch_ticket ? std::string("REQUIRED (control-plane matchmake)") : std::string("not required (standalone)"))
            << "\n";
  // OD-2 D2: surface the cap mode so an operator can tell protection is
  // active — peer cap always (nonzero default), IP level on or off.
  {
    const auto& c = host.config();
    std::cout << "pokox host: sign-in cap: per-peer " << c.sign_in_max_failures << "/" << c.sign_in_window_sec
              << "s cooldown " << c.sign_in_cooldown_sec << "s; per-IP "
              << (c.sign_in_ip_max_failures != 0 ? std::to_string(c.sign_in_ip_max_failures) + "/" +
                                                       std::to_string(c.sign_in_window_sec) + "s"
                                                 : std::string("off"))
              << "\n";
  }
  for (std::size_t i = 0; i < schema.fields.size(); ++i)
    std::cout << "  field " << (i + 1) << ": " << schema.fields[i].name << "\n";
  std::cout << "pokox host: stats: periodic snapshot every "
            << (stats_interval_sec != 0 ? std::to_string(stats_interval_sec) + "s" : std::string("off"))
            << "; hot-path log lines rate-limited (" << kDatagramLogBudget << " datagram / " << kWsLogBudget
            << " ws per interval)\n";
  std::cout << "listening on udp/" << port << "\n";

  poko::net::UdpSocket sock;
  try {
    sock.open();
    sock.bind(port);
  } catch (const std::exception& e) {
    std::cerr << "error: cannot bind udp/" << port << ": " << e.what() << "\n";
    return 1;
  }

  std::unique_ptr<poko::host::WsHost> ws;
  if (ws_port != 0) {
    try {
      ws = std::make_unique<poko::host::WsHost>(host, ws_port);
    } catch (const std::exception& e) {
      std::cerr << "error: cannot listen on ws/" << ws_port << ": " << e.what() << "\n";
      return 1;
    }
    std::cout << "listening on ws/" << ws->port() << "\n";
  }

  const std::uint16_t effective_ws_port = ws ? ws->port() : 0;
  std::uint64_t last_heartbeat_ms = 0;
  if (!control_host.empty() && control_port != 0) {
    const bool ok = register_slot_with_control(
        control_host, control_port, service_token, slot_id, schema.game_id, port, effective_ws_port);
    std::cout << "control-plane registration (" << control_host << ":" << control_port
              << "): " << (ok ? "ok" : "deferred") << std::endl;
  }

  const auto t0 = std::chrono::steady_clock::now();
  std::uint64_t last_tick = 0;
  // P6 D1: hot-path log lines are rate-limited (fixed budget per interval,
  // overflow summarized) and the stats snapshot is the periodic egress.
  poko::host::RateLimitedLog datagram_log(kDatagramLogBudget, 1000);
  poko::host::RateLimitedLog ws_log(kWsLogBudget, 1000);
  std::uint64_t last_stats_ms = 0;
  while (g_stop == 0) {
    const auto now_ms = elapsed_ms_since(t0);
    // P6 D1: idle-safe flush — a flood that ends inside one interval still
    // gets its drop summary printed once, exactly when the interval rolls.
    if (const auto d = datagram_log.take_pending_summary(now_ms); d.emit)
      std::cout << "datagram: dropped " << d.dropped << " log line(s) over budget\n";
    if (const auto d = ws_log.take_pending_summary(now_ms); d.emit)
      std::cout << "ws: dropped " << d.dropped << " poll line(s) over budget\n";
    if (ws) {
      const auto ws_handled = ws->poll(now_ms * host.config().tick_hz / 1000, 0);
      if (ws_handled > 0) {
        if (const auto d = ws_log.allow(now_ms); d.emit) {
          if (d.summary) std::cout << "ws: dropped " << d.dropped << " poll line(s) over budget\n";
          else std::cout << "ws: " << ws_handled << " payload(s)\n";
        }
      }
    }
    if (stats_interval_sec != 0 && now_ms - last_stats_ms >= static_cast<std::uint64_t>(stats_interval_sec) * 1000) {
      last_stats_ms = now_ms;
      std::cout << host.stats_snapshot().render_to_text() << "\n" << std::flush;
    }
    if (!control_host.empty() && control_port != 0 && now_ms - last_heartbeat_ms >= 20000) {
      last_heartbeat_ms = now_ms;
      (void)register_slot_with_control(
          control_host, control_port, service_token, slot_id, schema.game_id, port, effective_ws_port);
    }
    const auto now_tick = now_ms * host.config().tick_hz / 1000;
    if (now_tick > last_tick) {
      last_tick = now_tick;
      for (const auto& out : host.tick(now_tick)) {
        if (ws && ws->deliver(out)) continue;
        const auto sep = out.peer_key.rfind(':');
        if (sep == std::string::npos) continue;
        sock.send_to(out.peer_key.substr(0, sep),
                     static_cast<std::uint16_t>(std::strtoul(out.peer_key.c_str() + sep + 1, nullptr, 10)),
                     out.bytes);
      }
    }
    const auto now_ms2 = elapsed_ms_since(t0);
    const auto next_tick_ms = (last_tick + 1) * 1000 / host.config().tick_hz;
    const auto wait = next_tick_ms > now_ms2 ? next_tick_ms - now_ms2 : 0;
    // With WebSocket peers the UDP wait is capped so their frames are serviced
    // at a few milliseconds' latency instead of one tick.
    const auto limit = ws ? std::min<std::uint64_t>(wait, 5) : wait;
    auto recv = sock.receive(static_cast<int>(std::min<std::uint64_t>(limit, 50)));
    if (recv.error != poko::net::SocketError::none || recv.payload.empty()) continue;
    const std::string peer_key = recv.sender_host + ":" + std::to_string(recv.sender_port);
    auto reply = host.handle_datagram(peer_key, recv.payload.data(), recv.payload.size(),
                                      elapsed_ms_since(t0) * host.config().tick_hz / 1000);
    // P6 D1: structured and rate-limited in place of the per-datagram print.
    // The payload is never echoed (a SIGNIN token rode it once); the line
    // carries the peer and size, and obeys the per-second budget with a drop
    // summary when the interval rolls.
    if (const auto d = datagram_log.allow(elapsed_ms_since(t0)); d.emit) {
      if (d.summary) std::cout << "datagram: dropped " << d.dropped << " log line(s) over budget\n";
      else std::cout << "datagram from=" << peer_key << " bytes=" << recv.payload.size() << "\n";
    }
    if (!reply.empty()) sock.send_to(recv.sender_host, recv.sender_port, reply);
  }

  std::cout << "shutting down\n";
  return 0;
}
