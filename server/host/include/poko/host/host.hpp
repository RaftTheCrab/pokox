// DEMO-01: one runnable server host over the finished server libraries.
//
// server/host wraps the four server modules into a single in-process game
// server, the way the Worker process will (spec 07):
//
//   identity   (IDN-01)     sign-in: verified Firebase uid -> PokoX account
//   matchmaker (BAK-09..14) slot registry, allocator + HMAC tickets,
//                           queue, reconnection gate
//   authority  (BAK-02/05)  one PkbAuthority per session: proposals, policy
//                           enforcement, committed snapshots, spec-05 hash
//   net        (NET-01/03)  UDP datagrams, HMAC frames (the transport loop
//                           itself lives in main.cpp; this header is the
//                           protocol state machine so the unit test can
//                           drive it without a socket)
//
// Wire protocol (demo transport; TLS termination at the VPS is DEMO-02):
//
//   Control plane — plain ASCII datagrams, one verb per datagram:
//     SIGNIN <firebase-id-token>
//       -> "OK SIGNIN <user_id>" | "ERR <reason>"
//       (the token is a verified Firebase ID token — see handle_sign_in;
//        any rejected or unconfigured sign-in answers a generic "ERR" that
//        never echoes the claim)
//     JOIN <request_id> [version]
//       -> "OK JOIN <session> <slot> <version> <nonce> <mac_hex> <tick>"
//        | "WAKING <slot>" | "QUEUED <position> <eta>" | "ERR <reason>"
//     LAUNCH <session_id> <slot_id> <game_id> <word_key> <issued_at>
//            <expires_at> <mac_hex>
//       -> "OK LAUNCH" | "ERR <reason>"
//       (P6 D3: the control-plane launch ticket — the matchmake reply's
//        fields and MAC verbatim. Required before JOIN when the host runs
//        with a control plane; the MAC verifies against the shared ticket
//        secret, so only a control-plane-issued ticket can seat a session)
//     LEAVE             -> "OK LEAVE" | "ERR not-joined"
//     RECONNECT <session> <nonce>
//       -> "OK RECONNECT <session> <slot> <version> <nonce> <mac_hex> <resume>"
//        | "ERR reconnect"
//     PING              -> "OK PONG"
//     WATCH             -> "OK WATCH" | "ERR sign-in-first"
//     CHAT <message...> -> "OK CHAT" | "ERR chat <reason>"; relayed on the
//                          next tick as "CHAT <uid> <text>" to every WATCHing
//                          signed-in peer (the host attributes the author)
//     PRESENCE <uid> <online|in-game> [game_id]
//                       -> pushed to WATCHing peers on presence transitions
//
//   Game plane — NET-03 frames (first byte 0x15), HMAC key = the ticket MAC
//   from the JOIN/RECONNECT reply (16 bytes). Off-path injection needs the
//   MAC; an eavesdropper on the plaintext datagram sees everything, which
//   is exactly what TLS at the VPS covers in the deployed demo. Payload
//   verbs:
//     INPUT <field_id> <value>  -> "ACK <accepted|discarded> <field_id>"
//     STATE                     -> "SNAP ..."
//   Every committed tick the host broadcasts one SNAP frame per client:
//     "SNAP <tick> <hash_hex> <n> <id>=<value> ..." (ascending field id)
//
// All verbs take server-assigned time (the caller's now_tick), so the unit
// test is deterministic. Untrusted input is bounded: verbs/args are length-
// capped and parsed with overflow-checked loops, and every malformed
// datagram answers "ERR" (or silence for unauthenticated frames) — never a
// crash.
#ifndef POKO_HOST_HOST_HPP
#define POKO_HOST_HOST_HPP

#include "poko/authority/pkb_schema.hpp"
#include "poko/authority/replay_ring.hpp"
#include "poko/economy/faucet.hpp"
#include "poko/economy/ledger.hpp"
#include "poko/host/host_physics.hpp"
#include "poko/host/host_stats.hpp"
#include "poko/host/rule_runner.hpp"
#include "poko/identity/account_store_selector.hpp"
#include "poko/identity/sign_in.hpp"
#include "poko/identity/worker_auth.hpp"
#include "poko/matchmaker/allocator.hpp"
#include "poko/matchmaker/match_queue.hpp"
#include "poko/matchmaker/reconnect.hpp"
#include "poko/matchmaker/slot_registry.hpp"
#include "poko/net/frame.hpp"
#include "poko/net/udp_echo.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <functional>
#include <limits>
#if defined(__GLIBC__)
#include <malloc.h> // OD-6 D3: mallinfo2 for the periodic summary line
#endif
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace poko::host {

// The demo scene .pkB (spec 05 text form), used when no --schema is given.
// Field ids are declaration order starting at 1. p1_*..p4_* are per-player
// slot fields: player slot k -- a client's authority client id -- is the
// only client whose framed INPUT may write p<k>_*. (D1)
inline constexpr std::string_view kDemoSchemaText =
    "# DEMO-01 demo scene (Dec 22 milestone)\n"
    "game poko-demo\n"
    "seed 7\n"
    "field cube_x int Validated bits=16 signed=true initial=0\n"
    "field cube_y int Validated bits=16 signed=true initial=0\n"
    "field look_yaw int Validated bits=16 signed=true initial=0\n"
    "field score int ServerOwned bits=32 initial=0\n"
    // D1/D22-03a: per-player slot fields, four player slots. Ids 1-4 above
    // are untouched (wire compatibility); p1_* starts at id 5.
    "field p1_x int Validated bits=16 signed=true initial=0\n"
    "field p1_z int Validated bits=16 signed=true initial=0\n"
    "field p1_yaw int Validated bits=16 signed=true initial=0\n"
    "field p1_score int ServerOwned bits=32 initial=0\n"
    "field p2_x int Validated bits=16 signed=true initial=0\n"
    "field p2_z int Validated bits=16 signed=true initial=0\n"
    "field p2_yaw int Validated bits=16 signed=true initial=0\n"
    "field p2_score int ServerOwned bits=32 initial=0\n"
    "field p3_x int Validated bits=16 signed=true initial=0\n"
    "field p3_z int Validated bits=16 signed=true initial=0\n"
    "field p3_yaw int Validated bits=16 signed=true initial=0\n"
    "field p3_score int ServerOwned bits=32 initial=0\n"
    "field p4_x int Validated bits=16 signed=true initial=0\n"
    "field p4_z int Validated bits=16 signed=true initial=0\n"
    "field p4_yaw int Validated bits=16 signed=true initial=0\n"
    "field p4_score int ServerOwned bits=32 initial=0\n"
    // S1 (BAK-06): movement plausibility ships inside the schema text so
    // every session loads it by default. Units are centimetres at 30 Hz:
    // 40 cm/tick caps a player at 12 m/s, 800 cm is the 8 m arena half
    // extent (docs/plan/22), and yaw is Validated with a +-180 bound and a
    // 90 deg/tick turn cap — no Trusted movement fields remain.
    "rule \"velocity_cap\" on cube_x\n"
    "assert le(abs(sub(value, previous)), 100.0)\n"
    "rule \"bounds\" on cube_x\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"velocity_cap\" on cube_y\n"
    "assert le(abs(sub(value, previous)), 100.0)\n"
    "rule \"bounds\" on cube_y\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"turn_cap\" on look_yaw\n"
    "assert le(abs(sub(value, previous)), 90.0)\n"
    "rule \"yaw_bounds\" on look_yaw\n"
    "assert le(abs(value), 180.0)\n"
    "rule \"velocity_cap\" on p1_x\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p1_x\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"velocity_cap\" on p1_z\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p1_z\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"turn_cap\" on p1_yaw\n"
    "assert le(abs(sub(value, previous)), 90.0)\n"
    "rule \"yaw_bounds\" on p1_yaw\n"
    "assert le(abs(value), 180.0)\n"
    "rule \"velocity_cap\" on p2_x\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p2_x\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"velocity_cap\" on p2_z\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p2_z\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"turn_cap\" on p2_yaw\n"
    "assert le(abs(sub(value, previous)), 90.0)\n"
    "rule \"yaw_bounds\" on p2_yaw\n"
    "assert le(abs(value), 180.0)\n"
    "rule \"velocity_cap\" on p3_x\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p3_x\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"velocity_cap\" on p3_z\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p3_z\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"turn_cap\" on p3_yaw\n"
    "assert le(abs(sub(value, previous)), 90.0)\n"
    "rule \"yaw_bounds\" on p3_yaw\n"
    "assert le(abs(value), 180.0)\n"
    "rule \"velocity_cap\" on p4_x\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p4_x\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"velocity_cap\" on p4_z\n"
    "assert le(abs(sub(value, previous)), 40.0)\n"
    "rule \"bounds\" on p4_z\n"
    "assert le(abs(value), 800.0)\n"
    "rule \"turn_cap\" on p4_yaw\n"
    "assert le(abs(sub(value, previous)), 90.0)\n"
    "rule \"yaw_bounds\" on p4_yaw\n"
    "assert le(abs(value), 180.0)\n";

inline constexpr const char* kRealm = "demo"; // one realm for the demo host

struct HostConfig {
  std::uint32_t tick_hz = 30;       // authority ticks per second
  std::uint32_t game_version = 1;   // the one version this host serves
  std::uint32_t platform_slots = 1; // registered at start (cap: 3 per game)
  std::string ticket_secret;        // required; fail closed when empty
  authority::PkbSchema schema;
  std::string rule_source;          // optional Mute rule module (fn tick(n: i32) -> i32)
  // P3: the rule pack the host's character physics reads (gravity, hazard
  // pushback, goal-pad impulse). Defaults are the neutral P1 movement rules.
  physics::CharacterRules physics_rules;
  // OD-1 D1: verified SIGNIN. The wire form is `SIGNIN <firebase-id-token>`;
  // the token must carry the Firebase project's claims, a signature that
  // rsa_verify accepts, and exp/iat (unix seconds — real tokens, unlike the
  // tick-derived session clock, so the wall clock is injected). Any missing
  // piece fails every SIGNIN closed: there is no unverified fallback.
  std::string firebase_project_id;
  identity::FirebaseTokenVerifier::RsaVerify rsa_verify;
  std::function<std::int64_t()> unix_now;
  // OD-2 D2: SIGNIN failure caps, keyed per peer_key and (when enabled) per
  // source IP. Counted only on failed attempts, cleared on any successful
  // SIGNIN, windowed by unix_now. Nonzero defaults so a host that never
  // configures them is still protected — unset never means disabled; only
  // sign_in_ip_max_failures == 0 turns the per-IP level off (the
  // --sign-in-ip-cap=off escape hatch for shared-address topologies).
  std::uint32_t sign_in_max_failures = 5;     // failures per peer_key per window
  std::uint32_t sign_in_window_sec = 300;     // failure-counting window (wall clock)
  std::uint32_t sign_in_cooldown_sec = 900;   // lockout duration after tripping
  std::uint32_t sign_in_ip_max_failures = 30; // failures per IP per window; 0 = off
  // P6 D3 (P0-6): when true, a JOIN seats no session until the peer has
  // presented a control-plane launch ticket (LAUNCH) whose truncated HMAC —
  // keyed by the shared ticket secret, the same key the control plane's
  // signLaunchTicket uses — verifies and has not expired. Off in this struct
  // so embedded/in-process hosts opt in explicitly; the production entry
  // point (server/host/main.cpp) turns it ON by default and --standalone or
  // $POKO_REQUIRE_LAUNCH_TICKET=0 opts a local host out.
  bool require_launch_ticket = false;
  // S4: the developer account a session's play-payout faucet credits on the
  // host ledger; every session of this host is stamped with it.
  std::string economy_developer_id = "poko";
};

struct Outgoing {
  std::string peer_key; // "host:port", as passed to handle_datagram
  std::vector<std::uint8_t> bytes;
};

// P3 D1: chat is bounded on the wire - the sanitized remainder after the
// CHAT verb, control characters already stripped.
inline constexpr std::size_t kMaxChatChars = 256;

// OD-1 D1: a real Firebase ID token is a roughly kilobyte JWS — far over the
// text tokenizer's 128-char token cap — so SIGNIN parses the raw remainder
// after the verb (the CHAT precedent). Tokens over this bound are refused,
// never parsed.
inline constexpr std::size_t kMaxSignInTokenChars = 4096;

// P6 D3 (P0-6): the control-plane launch ticket, host side. The MAC is the
// control plane's signLaunchTicket verbatim — HMAC-SHA256 over the canonical
// ticket text, truncated to 8 bytes, lowercase hex on the wire — and the TTL
// matches the matchmake route's 30 s. Like SIGNIN, LAUNCH parses the raw
// remainder after the verb: one ticket field exceeds the tokenizer's caps.
inline constexpr std::size_t kMaxLaunchFieldChars = 128;
inline constexpr std::size_t kLaunchMacHexChars = 16; // 8-byte truncated HMAC
inline constexpr std::uint64_t kLaunchTicketTtlSec = 30;

// P3 D1: presence refresh cadence to the control plane, matching the
// slot-heartbeat period in main.cpp.
inline constexpr std::uint64_t kPresenceRefreshSec = 20;

// OD-2 D2: the per-IP failure ceiling keys on the host portion of a peer_key
// ("host:port") — the same parse the UDP reply path already does. WS keys
// ("ws:host:port" / "ws:conn-N") never reach this: their per-IP bucket is
// keyed by the full peer_key, which still aggregates reconnects per address
// and decays with the shared window.
[[nodiscard]] inline std::string ip_of_peer_key(const std::string& peer_key) {
  const auto sep = peer_key.find(':');
  return sep == std::string::npos ? peer_key : peer_key.substr(0, sep);
}

// One presence transition, user-keyed. state is "online", "in-game" or
// "offline"; game_id/slot_id are meaningful only in-game. The same struct
// rides the text plane (the PRESENCE verb) and the worker push.
struct PresenceEvent {
  std::string user_id;
  std::string state;
  std::string game_id;
  std::uint32_t slot_id = 0;
};

// Current presence for one user (the transition history is not kept).
struct PresenceEntry {
  std::string state;
  std::string game_id;
  std::uint32_t slot_id = 0;
};

// Injectable sink for presence transitions - the real one POSTs
// /v1/presence from main.cpp; host_test installs a recording fake. The
// host itself never opens a socket.
struct PresencePusher {
  virtual ~PresencePusher() = default;
  virtual void push(const PresenceEvent& event) = 0;
};

class HostServer {
public:
  explicit HostServer(HostConfig config, std::uint64_t first_session_id = 1)
      : cfg_(std::move(config)),
        signer_(cfg_.ticket_secret),
        reconnect_(registry_, signer_),
        allocator_(/*latency_weight=*/1.0, /*load_penalty=*/1.0, /*platform_ccu_now=*/0),
        next_session_id_(first_session_id) {
    if (!cfg_.firebase_project_id.empty() && cfg_.rsa_verify && cfg_.unix_now) {
      // OD-1 D1: the token verifier exists only fully configured; an
      // unconfigured host refuses every SIGNIN (fail closed) instead of
      // trusting any claim.
      token_verifier_.emplace(cfg_.firebase_project_id, cfg_.rsa_verify);
    }
    if (!cfg_.rule_source.empty()) {
      (void)rule_runner_.load(cfg_.rule_source);
    }
    // S1: rule blocks carried in the schema text are validated once here and
    // fail closed — an unparsable rule must never silently leave a session
    // with unchecked movement fields.
    if (!cfg_.schema.rules_text.empty()) {
      authority::PkbAuthority probe(cfg_.schema, 0);
      const auto rerr = probe.load_rules(cfg_.schema.rules_text);
      if (rerr.code != authority::RuleLoadError::Code::none)
        throw std::runtime_error("schema rules: " + rerr.detail);
    }
    if (cfg_.require_launch_ticket && !cfg_.unix_now) {
      // P6 D3: fail closed at construction — launch-ticket expiry cannot be
      // enforced without wall time, so the configuration is unusable.
      throw std::runtime_error("require_launch_ticket needs unix_now");
    }
    field_player_slot_.assign(cfg_.schema.fields.size() + 1, 0); // id 0: no field
    for (std::size_t i = 0; i < cfg_.schema.fields.size(); ++i) {
      const auto& f = cfg_.schema.fields[i];
      const std::uint32_t fid = static_cast<std::uint32_t>(i + 1);
      if (f.name == "score" && f.policy == authority::Policy::server_owned) {
        score_field_id_ = fid;
      } else if (f.name == "cube_x") {
        cube_x_field_id_ = fid;
      } else if (f.name == "cube_y") {
        cube_y_field_id_ = fid;
      }
      field_player_slot_[fid] = player_slot_of_name(f.name);
      const std::uint32_t slot = field_player_slot_[fid];
      if (slot >= 1 && slot <= 4) {
        const std::string prefix = "p" + std::to_string(slot) + "_";
        if (f.name == prefix + "x") slot_x_field_[slot - 1] = fid;
        else if (f.name == prefix + "z") slot_z_field_[slot - 1] = fid;
        else if (f.name == prefix + "score") slot_score_field_[slot - 1] = fid;
      }
    }
  }

  [[nodiscard]] bool rule_loaded() const noexcept { return rule_runner_.is_ready(); }
  // Which account store this host selected ("postgres" or "in-memory") — the
  // startup log surfaces it so operators can tell persistence is active.
  [[nodiscard]] const std::string& account_store_name() const noexcept {
    return accounts_.active_name();
  }
  [[nodiscard]] const std::string& rule_error() const noexcept { return rule_runner_.error(); }

  // S3: replay ring access + clip export. The ring holds the last 64 authority
  // ticks (snapshot field values, projected hash, rejection bucket, accepted
  // inputs as `input` events); export_replay encodes the whole ring in the
  // deterministic CBOR wire form and export_replay_clip restricts it to the
  // [start_tick, end_tick) range a moderation clip points at (MOD-11).
  [[nodiscard]] const authority::ReplayRing* replay_ring(std::uint32_t session_id) const noexcept {
    const auto it = sessions_.find(session_id);
    return it == sessions_.end() ? nullptr : &it->second.replay;
  }

  [[nodiscard]] std::vector<std::uint8_t> export_replay(std::uint32_t session_id) const {
    const auto* ring = replay_ring(session_id);
    return ring ? authority::encode_replay(*ring) : std::vector<std::uint8_t>{};
  }

  [[nodiscard]] std::vector<std::uint8_t> export_replay_clip(std::uint32_t session_id,
                                                             std::uint64_t start_tick,
                                                             std::uint64_t end_tick) const {
    const auto it = sessions_.find(session_id);
    if (it == sessions_.end() || start_tick >= end_tick) return {};
    authority::ReplayRing clipped;
    for (const auto& t : it->second.replay.ticks())
      if (t.tick >= start_tick && t.tick < end_tick) clipped.record(t);
    if (clipped.size() == 0) return {};
    return authority::encode_replay(clipped);
  }

  // S4: the host ledger every play-payout faucet claim is posted to. The
  // only currency path out of a session: claim() issues the play_payout
  // transaction and post() rejects a repeat tx_id or unbalanced rows.
  [[nodiscard]] const economy::Ledger& ledger() const noexcept { return ledger_; }

  // Register one platform slot (Ready — this host is the slot process).
  // Numeric ids are 1-based; the registry caps platform slots at 3 per game.
  [[nodiscard]] bool add_slot(std::uint32_t numeric_id, std::uint64_t now_tick) {
    matchmaker::SlotRegistry::Slot s;
    s.slot_id = slot_key(numeric_id);
    s.game_id = cfg_.schema.game_id;
    s.source = matchmaker::SlotRegistry::Source::platform;
    s.state = matchmaker::SlotRegistry::State::ready;
    s.region = "local";
    s.last_heartbeat_tick = now_tick;
    const auto r = registry_.register_slot(s, now_tick);
    if (r != matchmaker::SlotRegistry::Register::registered) return false;
    slot_ids_.push_back(numeric_id);
    return true;
  }

  // One datagram from peer_key ("host:port"). Returns the reply datagram,
  // or an empty vector for silence (unauthenticated/rejected frames).
  [[nodiscard]] std::vector<std::uint8_t> handle_datagram(const std::string& peer_key,
                                                          const std::uint8_t* data, std::size_t len,
                                                          std::uint64_t now_tick) {
    if (peer_key.empty() || data == nullptr || len == 0 || len > net::kMaxDatagramBytes) {
      note_err(HostErrKind::malformed);
      return {};
    }
    const auto now_sec = now_tick / std::max<std::uint32_t>(1, cfg_.tick_hz);
    // M34: no expiry sweep here. Expiry is time-driven, not traffic-driven:
    // tick() sweeps once per tick through heartbeat, and admit(),
    // platform_ccu() and ready_slots() each sweep before they decide. A
    // sweep per datagram made expiry cost scale with packet rate.
    if (static_cast<std::size_t>(data[0]) ==
        (static_cast<std::size_t>(net::kFrameVersion) << 4 | net::kFrameMagic)) {
      return handle_game_frame(peer_key, data, len);
    }
    return handle_text(peer_key, std::string_view(reinterpret_cast<const char*>(data), len), now_sec);
  }

  // Advance every live session one authority tick, heartbeat the slots,
  // promote waking slots and drain the queue. Returns the datagrams to send.
  [[nodiscard]] std::vector<Outgoing> tick(std::uint64_t now_tick) {
    const auto tick_started = std::chrono::steady_clock::now();
    std::vector<Outgoing> out;
    const auto now_sec = now_tick / std::max<std::uint32_t>(1, cfg_.tick_hz);
    last_now_tick_ = now_tick; // server-assigned time for the command handlers

    // This process is the slot: it heartbeats itself, and a wake it began
    // is instantaneous (promote Waking -> Ready on the next tick).
    for (auto it = slot_ids_.begin(); it != slot_ids_.end();) {
      const auto id = *it;
      if (!registry_.heartbeat(slot_key(id), slot_players(id), now_sec)) {
        it = slot_ids_.erase(it);  // registry dropped the slot: stop advertising it
        continue;
      }
      const auto* s = registry_.find(slot_key(id));
      if (s && s->state == matchmaker::SlotRegistry::State::waking)
        (void)registry_.wake_ready(slot_key(id), now_sec);  // false = left Waking meanwhile
      ++it;
    }

    drain_queue(out, now_sec);
    drain_presence(out, now_sec); // P3 D1: transitions, then the 20 s refresh
    drain_chat(out);

    for (auto& [id, session] : sessions_) {
      if (session.clients.empty()) continue;
      if (rule_runner_.is_ready()) {
        if (session.player_handle != mute::kWorldInvalidHandle &&
            cube_x_field_id_ != 0 && cube_y_field_id_ != 0) {
          const auto cx = session.game.authority().value_of(cube_x_field_id_).value_or(0);
          const auto cy = session.game.authority().value_of(cube_y_field_id_).value_or(0);
          (void)mute::world_write_transform(
              session.script_world, session.player_handle,
              math::FixedVec3{math::Fixed::from_int(static_cast<std::int32_t>(cx)),
                              math::Fixed::zero(),
                              math::Fixed::from_int(static_cast<std::int32_t>(cy))},
              math::Fixed::zero());
        }
        const std::int32_t points =
            rule_runner_.step(session.script_world, static_cast<std::int32_t>(now_tick));
        if (points != 0 && score_field_id_ != 0) {
          const std::int64_t cur = session.game.authority().value_of(score_field_id_).value_or(0);
          (void)session.game.authority().set_authoritative(score_field_id_, cur + points);
        }
        // S2: per-slot scores from per-slot state. Each seated slot's own
        // p<k>_x / p<k>_z drives its own script world, and the rule runner's
        // points land on p<k>_score.
        for (std::size_t k = 0; k < 4; ++k) {
          if (slot_x_field_[k] == 0 || slot_z_field_[k] == 0 || slot_score_field_[k] == 0) continue;
          if (session.slot_player_handles[k] == mute::kWorldInvalidHandle) continue;
          bool seated = false;
          for (const auto& [peer_key, cid] : session.clients) {
            (void)peer_key;
            if (cid == k + 1) { seated = true; break; }
          }
          if (!seated) continue;
          const auto px = session.game.authority().value_of(slot_x_field_[k]).value_or(0);
          const auto pz = session.game.authority().value_of(slot_z_field_[k]).value_or(0);
          (void)mute::world_write_transform(
              session.slot_worlds[k], session.slot_player_handles[k],
              math::FixedVec3{math::Fixed::from_int(static_cast<std::int32_t>(px)),
                              math::Fixed::zero(),
                              math::Fixed::from_int(static_cast<std::int32_t>(pz))},
              math::Fixed::zero());
          const std::int32_t slot_points =
              rule_runner_.step(session.slot_worlds[k], static_cast<std::int32_t>(now_tick));
          if (slot_points != 0) {
            const std::int64_t cur = session.game.authority().value_of(slot_score_field_[k]).value_or(0);
            (void)session.game.authority().set_authoritative(slot_score_field_[k], cur + slot_points);
          }
        }
      }
      // P1: host-authoritative character step. The validated p<k>_x /
      // p<k>_z proposals are movement requests: each seated slot walks its
      // capsule toward the request at the controller's move speed and the
      // physics-resolved cm position replaces the pending proposal, so the
      // snapshot and its projected hash carry the server's answer.
      {
        const auto hz = std::max<std::uint32_t>(1, cfg_.tick_hz);
        const math::Fixed dt = math::Fixed::from_raw(static_cast<std::int32_t>(65536 / hz));
        std::array<std::optional<std::int64_t>, 4> wish_x{};
        std::array<std::optional<std::int64_t>, 4> wish_z{};
        for (std::size_t k = 0; k < 4; ++k) {
          if (slot_x_field_[k] == 0 || slot_z_field_[k] == 0) continue;
          bool seated = false;
          for (const auto& [peer_key, cid] : session.clients) {
            (void)peer_key;
            if (cid == k + 1) { seated = true; break; }
          }
          if (!seated) continue;
          // The authority commits the first accepted proposal per tick; the
          // movement request is the same one.
          for (const auto& in : session.pending_inputs) {
            if (in.client_id != k + 1) continue;
            if (!wish_x[k] && in.field_id == slot_x_field_[k]) wish_x[k] = in.value;
            if (!wish_z[k] && in.field_id == slot_z_field_[k]) wish_z[k] = in.value;
          }
          // A slot with no pending request still takes a zero-length step so
          // gravity and the rule-pack dynamics (hazard pushback) run each tick.
          const std::int64_t cur_x = session.game.authority().value_of(slot_x_field_[k]).value_or(0);
          const std::int64_t cur_z = session.game.authority().value_of(slot_z_field_[k]).value_or(0);
          HostPhysicsWorld::StepResult resolved;
          if (session.physics.step(k, cur_x, cur_z, wish_x[k].value_or(cur_x),
                                   wish_z[k].value_or(cur_z), dt, &resolved)) {
            (void)session.game.set_recomputed(slot_x_field_[k], resolved.x);
            (void)session.game.set_recomputed(slot_z_field_[k], resolved.z);
          }
        }
      }
      const authority::Snapshot snap = session.game.authority().tick();
      // S3: record the authority tick into the replay ring — snapshot field
      // values, projected hash, the rejection bucket, and the inputs that
      // were accepted since the previous tick.
      {
        authority::ReplayTick rt;
        rt.tick = static_cast<std::uint32_t>(snap.tick);
        rt.projected_hash = snap.projected_hash;
        rt.rejected = session.tick_rejected;
        session.tick_rejected = false;
        rt.fields.reserve(snap.fields.size());
        for (const auto& f : snap.fields) rt.fields.push_back(f.value);
        for (const auto& in : session.pending_inputs) {
          authority::ReplayEvent ev;
          ev.kind = authority::ReplayEvent::Kind::input;
          ev.tick = rt.tick;
          ev.subject = in.client_id;
          ev.detail = std::to_string(in.field_id) + "=" + std::to_string(in.value);
          rt.events.push_back(std::move(ev));
        }
        session.pending_inputs.clear();
        session.replay.record(rt);
      }
      // S4: issue the activity-proof play-payout challenge once per 30 s
      // window; remember the bucket it belongs to for the claim path.
      {
        const std::uint64_t econ_ms =
            now_tick * 1000ull / std::max<std::uint32_t>(1, cfg_.tick_hz);
        if (const economy::Challenge* c = session.faucet.issue(econ_ms)) {
          if (c->id != session.last_challenge_id) {
            session.last_challenge_id = c->id;
            session.challenge_buckets[c->id] = c->bucket;
            if (std::find(session.faucet_buckets.begin(), session.faucet_buckets.end(),
                          c->bucket) == session.faucet_buckets.end())
              session.faucet_buckets.push_back(c->bucket);
          }
        }
      }
      reconnect_.advance(id, now_sec);
      const auto payload = snapshot_payload(snap);
      for (const auto& [peer_key, client_id] : session.clients) {
        (void)client_id;
        auto pit = peers_.find(peer_key);
        if (pit == peers_.end()) continue;
        out.push_back({peer_key, make_frame(pit->second, id, payload)});
      }
    }
    // Active sessions were advanced above, so only disconnected sessions
    // can expire here. Their reserved platform seat must be released or
    // silent disconnects eventually exhaust platform CCU.
    for (const std::uint32_t session_id : reconnect_.prune(now_sec)) {
      const auto sit = sessions_.find(session_id);
      if (sit == sessions_.end() || !sit->second.clients.empty()) continue;
      const std::uint32_t slot_id = sit->second.slot_id;
      // P3 D1: the expired seat was these users' last in-game anchor. A
      // user with a live peer (re-signed in elsewhere) falls back to
      // online; one with no peer went offline when its socket dropped.
      std::vector<std::string> seat_users;
      seat_users.reserve(sit->second.user_clients.size());
      for (const auto& [user, client] : sit->second.user_clients) {
        (void)client;
        seat_users.push_back(user);
      }
      // S4: committed session — claim every proven play-payout bucket and
      // post it through the idempotent ledger path. claim() marks the bucket
      // paid and the ledger dedupes on the transaction id, so a bucket can
      // never mint twice.
      {
        const std::uint64_t econ_ms =
            now_tick * 1000ull / std::max<std::uint32_t>(1, cfg_.tick_hz);
        for (const std::uint64_t bucket : sit->second.faucet_buckets) {
          if (auto tx = sit->second.faucet.claim(bucket, econ_ms)) (void)ledger_.post(*tx);
        }
      }
      sessions_.erase(sit);
      [[maybe_unused]] const bool released = registry_.release(slot_key(slot_id));
      for (const auto& user : seat_users) {
        bool has_peer = false;
        for (const auto& [key, peer] : peers_)
          if (peer.user_id == user) { has_peer = true; break; }
        queue_presence(user, has_peer ? "online" : "offline", "", 0);
      }
    }
    ++ticks_;
    ++tick_ms_hist_[tick_hist_bucket(std::chrono::steady_clock::now() - tick_started)];
    return out;
  }

  // Introspection for the banner, monitoring and the unit test.
  [[nodiscard]] std::size_t session_count() const { return sessions_.size(); }
  [[nodiscard]] std::size_t peer_count() const { return peers_.size(); }
  // OD-6 D3: the retained replay-guard size, so a burn-in can watch the
  // nonce set plateau instead of inferring it from RSS alone.
  [[nodiscard]] std::size_t used_nonce_count() const { return reconnect_.used_nonce_count(); }
  // OD-2 D2 test observability: live SIGNIN failure buckets (peer-level plus
  // IP-level) — the pruning invariant asserts this stays bounded.
  [[nodiscard]] std::size_t sign_in_failure_buckets() const {
    return sign_in_peer_failures_.size() + sign_in_ip_failures_.size();
  }
  [[nodiscard]] std::size_t session_clients(std::uint32_t session_id) const {
    const auto it = sessions_.find(session_id);
    return it == sessions_.end() ? 0 : it->second.clients.size();
  }
  [[nodiscard]] std::uint32_t session_client_of(std::uint32_t session_id, const std::string& user) const {
    const auto it = sessions_.find(session_id);
    if (it == sessions_.end()) return 0;
    const auto uit = it->second.user_clients.find(user);
    return uit == it->second.user_clients.end() ? 0 : uit->second;
  }
  [[nodiscard]] std::uint32_t slot_players(std::uint32_t numeric_id) const {
    const auto* s = registry_.find(slot_key(numeric_id));
    return s ? s->players : 0;
  }
  [[nodiscard]] std::size_t queue_depth(std::uint64_t now_tick) {
    return queue_.depth(kRealm, now_tick / std::max<std::uint32_t>(1, cfg_.tick_hz));
  }
  [[nodiscard]] const HostConfig& config() const { return cfg_; }

  // P6 D1: the observability snapshot the periodic log line renders and the
  // load harness (D2) reads. Cumulative counters plus live state; the tick
  // histogram counts every completed tick by whole-millisecond duration.
  [[nodiscard]] HostStats stats_snapshot() const {
    HostStats s;
    s.tick_ms_hist = tick_ms_hist_;
    s.ticks = ticks_;
    s.joins = joins_;
    s.leaves = leaves_;
    s.errors = err_counts_;
    for (const auto id : slot_ids_)
      if (id < kMaxStatSlots) s.slot_ccu[id] = slot_players(id);
    s.sessions = static_cast<std::uint32_t>(sessions_.size());
    s.peers = static_cast<std::uint32_t>(peers_.size());
    // OD-6 D3: retained replay-guard size plus allocator totals. mallinfo2 is
    // glibc-only (glibc >= 2.33); other platforms report zeros and the line
    // still parses — the soak driver's num() treats a missing field as 0.
    s.used_nonces = reconnect_.used_nonce_count();
#if defined(__GLIBC__)
    const struct mallinfo2 mi = mallinfo2();
    s.mem_in_use = mi.uordblks;
    s.mem_arena = mi.arena;
#endif
    return s;
  }

  // P3 D1: presence sink injection (main.cpp installs the control-plane
  // pusher; tests install a fake) and read-only introspection.
  void set_presence_pusher(PresencePusher* pusher) { presence_pusher_ = pusher; }
  [[nodiscard]] const PresenceEntry* presence_of(const std::string& user_id) const {
    const auto it = presence_.find(user_id);
    return it == presence_.end() ? nullptr : &it->second;
  }

  // A dropped socket (WsHost notices a close, a fault or a refused write):
  // the endpoint leaves the session at once, so it stops counting in
  // `session_clients` and stops receiving ticks, but the seat stays — the
  // user's authority client waits for a RECONNECT that presents the ticket
  // nonce, and `attach` hands back that same client. Before this hook the
  // dead endpoint sat in the session until the host happened to evict it on
  // that reconnect, or forever when the player never came back. An
  // anonymous socket has no user to wait for, so its client goes too; a
  // queued socket leaves the queue the same way LEAVE would.
  void peer_disconnected(const std::string& peer_key) {
    const auto pit = peers_.find(peer_key);
    if (pit == peers_.end()) return;
    const bool seat_held = pit->second.session_id != 0;
    const std::string user_id = pit->second.user_id;
    if (seat_held) {
      const auto sit = sessions_.find(pit->second.session_id);
      if (sit != sessions_.end()) {
        detach_endpoint(sit->second, peer_key, pit->second.user_id, pit->second.client_id,
                        /*keep_seat=*/true);
      }
    }
    if (!pit->second.queued_request_id.empty()) {
      queued_peer_.erase(pit->second.queued_request_id);
      [[maybe_unused]] const bool dequeued = queue_.remove(kRealm, pit->second.queued_request_id);
    }
    peers_.erase(pit);
    // P3 D1: a dropped socket is not a departure while its seat is held -
    // presence stays in-game until the seat is released or pruned. A
    // seatless peer's record is gone with the socket, so its user is
    // offline (unless the same user holds another live endpoint).
    if (!seat_held && !user_id.empty()) {
      bool has_peer = false;
      for (const auto& [key, peer] : peers_)
        if (peer.user_id == user_id) { has_peer = true; break; }
      if (!has_peer) queue_presence(user_id, "offline", "", 0);
    }
  }

private:
  struct Peer {
    std::string user_id;          // set by SIGNIN
    std::uint32_t session_id = 0; // 0 = not joined
    std::uint32_t slot_id = 0;
    std::uint32_t client_id = 0;
    std::uint32_t version = 0;
    std::uint64_t nonce = 0;      // from the issued ticket
    std::vector<std::uint8_t> frame_key;
    std::deque<std::uint32_t> seen_seqs;
    std::uint32_t out_seq = 1;
    std::string queued_request_id; // present while queued
    bool subscribed = false;       // WATCH: receives CHAT/PRESENCE fan-out
    std::string launch_session_id; // P6 D3: verified control-plane ticket (empty = none)
  };

  // One queued chat message, attributed at accept time (the sender's own
  // uid - the wire never carries a client-chosen author). At most one per
  // peer per tick; pending_chat_ is keyed by peer key to enforce it.
  struct PendingChat {
    std::string user_id;
    std::string message;
  };

  // OD-2 D2: SIGNIN failure accounting for one key (a peer_key, or an IP for
  // the per-IP ceiling). Counting uses windowed buckets: failures counts
  // failed attempts inside the window that opened at window_start; tripping
  // the cap swaps the bucket for a cooldown_until deadline (0 = never
  // locked). During cooldown the bucket is empty — the counter restarts
  // after the lockout lifts, so a long slow-failure dribble can never ride
  // an old window into a second lockout.
  struct SignInFailureEntry {
    std::int64_t window_start = 0;
    std::uint32_t failures = 0;
    std::int64_t cooldown_until = 0;
  };

  [[nodiscard]] static bool sign_in_locked(const SignInFailureEntry& entry, std::int64_t now_unix) {
    return entry.cooldown_until != 0 && now_unix < entry.cooldown_until;
  }

  // Sliding lookups prune dead rows: UDP peer_keys are never erased
  // (peer_disconnected is unreachable on the UDP path), so the counter maps
  // must shed expired windows themselves or they grow unboundedly.
  void prune_sign_in_failures(std::int64_t now_unix) {
    const auto dead = [this, now_unix](const SignInFailureEntry& e) {
      const bool cooled = e.cooldown_until == 0 || now_unix >= e.cooldown_until;
      const bool window_gone =
          e.window_start == 0 ||
          now_unix - e.window_start >= static_cast<std::int64_t>(cfg_.sign_in_window_sec);
      return cooled && window_gone;
    };
    for (auto it = sign_in_peer_failures_.begin(); it != sign_in_peer_failures_.end();) {
      if (dead(it->second)) it = sign_in_peer_failures_.erase(it);
      else ++it;
    }
    for (auto it = sign_in_ip_failures_.begin(); it != sign_in_ip_failures_.end();) {
      if (dead(it->second)) it = sign_in_ip_failures_.erase(it);
      else ++it;
    }
  }

  // Record one failed attempt for `key` and trip the cooldown when its
  // bucket reaches `max` (D2-a: counted failures only, cooldown from now).
  void count_sign_in_failure(std::map<std::string, SignInFailureEntry>& map, const std::string& key, std::uint32_t max,
                             std::int64_t now_unix) {
    SignInFailureEntry& entry = map[key];
    if (entry.window_start <= 0 ||
        now_unix - entry.window_start >= static_cast<std::int64_t>(cfg_.sign_in_window_sec)) {
      entry.window_start = now_unix;
      entry.failures = 0;
    }
    if (++entry.failures >= max) {
      entry.cooldown_until = now_unix + static_cast<std::int64_t>(cfg_.sign_in_cooldown_sec);
      entry.window_start = 0;
      entry.failures = 0;
    }
  }

  // One session per occupied slot. PkbAuthority captures `this` in its hash
  // hook, so it must never be copied or moved: sessions_ is a std::map and
  // sessions are only ever constructed in place.
  struct HostSession {
    HostSession(std::uint32_t id, std::uint32_t slot, std::uint32_t version,
                const authority::PkbSchema& schema, const std::string& developer_id)
        : session_id(id), slot_id(slot), version(version),
          game(schema, static_cast<std::uint64_t>(id) * 0x9E3779B97F4A7C15ULL),
          faucet("s" + std::to_string(id), developer_id, economy::FaucetMode::standard,
                 static_cast<std::uint64_t>(id) * 0x9E3779B97F4A7C15ULL) {
      player_handle = mute::world_spawn(script_world, /*tag_mask=*/2u, {}, math::Fixed::zero());
      (void)mute::world_spawn(script_world, /*tag_mask=*/4u, {}, math::Fixed::zero());
      // S2: one script world per player slot so the rule runner scores each
      // slot from its own p<k>_x/p<k>_z state instead of the shared cube.
      for (std::size_t k = 0; k < 4; ++k) {
        slot_player_handles[k] =
            mute::world_spawn(slot_worlds[k], /*tag_mask=*/2u, {}, math::Fixed::zero());
        (void)mute::world_spawn(slot_worlds[k], /*tag_mask=*/4u, {}, math::Fixed::zero());
      }
      // S1: the schema's own rule blocks (velocity_cap, bounds, yaw) load into
      // the authority of every session; no --rules flag required.
      if (!schema.rules_text.empty()) (void)game.load_rules(schema.rules_text);
    }
    std::uint32_t session_id;
    std::uint32_t slot_id;
    std::uint32_t version;
    authority::PkbAuthority game;
    // S4: the activity-proofed play-payout faucet for this session; the maps
    // remember which bucket each challenge belongs to and every bucket the
    // session touched, so a committed session can claim its proven payouts.
    economy::Faucet faucet;
    std::uint64_t last_challenge_id = 0;
    std::unordered_map<std::uint64_t, std::uint64_t> challenge_buckets;
    std::vector<std::uint64_t> faucet_buckets;
    mute::WorldHostContext script_world;
    std::uint32_t player_handle = mute::kWorldInvalidHandle;
    std::array<mute::WorldHostContext, 4> slot_worlds{};
    std::array<std::uint32_t, 4> slot_player_handles{};
    // P1: per-slot kinematic character physics stepped in the host tick; its
    // resolved cm position is written back through set_recomputed.
    HostPhysicsWorld physics;
    // S3: the replay ring records every authority tick (snapshot fields,
    // hash, rejection flag) plus the inputs accepted for it.
    authority::ReplayRing replay;
    struct AcceptedInput {
      std::uint32_t field_id = 0;
      std::int64_t value = 0;
      std::uint32_t client_id = 0;
    };
    std::vector<AcceptedInput> pending_inputs;
    bool tick_rejected = false; // a proposal was discarded in the coming tick
    std::map<std::string, std::uint32_t> clients; // peer key -> client id
    std::map<std::string, std::uint32_t> user_clients; // user id -> client id
  };

  // ---- text (control plane) ----------------------------------------------

  // OD-1 D1: SIGNIN carries a Firebase ID token, verified before any account
  // is touched. The token rides the raw remainder after the verb (the CHAT
  // precedent — a real JWS is over the tokenizer's 128-char cap). A rejected
  // or unconfigured sign-in is a generic "ERR sign-in" that never echoes the
  // claim, and creates no peer record, no presence transition and no account
  // row. Empty/absent credentials keep the historical "ERR missing-uid".
  //
  // OD-2 D2: failed attempts are also counted — per peer_key always, per IP
  // above it (D2-b) — and a capped peer receives the same generic "ERR
  // sign-in" (D2-c: the reply must not reveal that a cap exists). Counting
  // happens at this one funnel, before the crypto, for both transports; the
  // window uses unix_now (wall clock), not tick time. A capped reply is the
  // ONLY effect: a signed-in peer's record — its seat, its queued position —
  // is never touched by a lockout.
  [[nodiscard]] std::vector<std::uint8_t> handle_sign_in(const std::string& peer_key,
                                                         std::string_view raw_token) {
    const std::int64_t now_unix = cfg_.unix_now ? cfg_.unix_now() : 0;
    prune_sign_in_failures(now_unix);
    const std::string ip = ip_of_peer_key(peer_key);
    const bool ip_cap_on = cfg_.sign_in_ip_max_failures != 0;
    // D2-c: a locked-out peer gets the same generic reply as any failure,
    // checked before the crypto so a lockout also saves the RSA work.
    const auto locked = [&](const std::map<std::string, SignInFailureEntry>& map, const std::string& key) {
      const auto it = map.find(key);
      return it != map.end() && sign_in_locked(it->second, now_unix);
    };
    if (locked(sign_in_peer_failures_, peer_key) || (ip_cap_on && locked(sign_in_ip_failures_, ip))) {
      note_err(HostErrKind::sign_in); // counted, but the failure caps are not re-charged during a lockout
      return bytes_of("ERR sign-in"); // generic; never reveals the cap or its reset
    }
    while (!raw_token.empty() && (raw_token.front() == ' ' || raw_token.front() == '\t' ||
                                  raw_token.front() == '\n' || raw_token.front() == '\r'))
      raw_token.remove_prefix(1);
    while (!raw_token.empty() && (raw_token.back() == ' ' || raw_token.back() == '\t' ||
                                  raw_token.back() == '\n' || raw_token.back() == '\r'))
      raw_token.remove_suffix(1);
    // Fail-closed ordering (D2-a): every rejection path counts a failure and
    // every reply is the generic one. missing-uid keeps its historical text
    // but still counts — it is an attacker-shaped datagram like any other.
    if (raw_token.empty()) return refuse_sign_in(peer_key, ip, ip_cap_on, now_unix, "ERR missing-uid");
    if (!token_verifier_ || !cfg_.unix_now) return refuse_sign_in(peer_key, ip, ip_cap_on, now_unix, "ERR sign-in");
    if (raw_token.size() > kMaxSignInTokenChars) return refuse_sign_in(peer_key, ip, ip_cap_on, now_unix, "ERR sign-in");
    const auto result = token_verifier_->verify(raw_token, now_unix);
    if (!result.token) return refuse_sign_in(peer_key, ip, ip_cap_on, now_unix, "ERR sign-in");
    identity::FirebaseIdentity id;
    id.uid = result.token->uid;
    id.email = result.token->email;
    id.display_name = result.token->display_name;
    try {
      const auto record = sign_in_.sign_in(id);
      Peer& p = peers_[peer_key]; // signed-in peers get (or keep) a record
      p.user_id = record.user_id;
      // OD-2 D2-a: any successful SIGNIN clears the peer's failure count
      // (and the IP bucket holding it), so an honest client's transient
      // failure can never reach a lockout.
      sign_in_peer_failures_.erase(peer_key);
      if (ip_cap_on) sign_in_ip_failures_.erase(ip);
      // P3 D1: sign-in is a presence transition - unless a held seat (a
      // dropped socket waiting for RECONNECT) already says in-game.
      if (presence_.find(record.user_id) == presence_.end())
        queue_presence(record.user_id, "online", "", 0);
      return bytes_of("OK SIGNIN " + record.user_id);
    } catch (const std::exception&) {
      return refuse_sign_in(peer_key, ip, ip_cap_on, now_unix, "ERR sign-in");
    }
  }

  // P6 D3 (P0-6): the control-plane launch ticket. The wire form is
  // `LAUNCH <session_id> <slot_id> <game_id> <word_key> <issued_at>
  // <expires_at> <mac_hex>` — the matchmake reply's fields and MAC
  // verbatim. The MAC is the control plane's signLaunchTicket: HMAC-SHA256
  // over the canonical ticket text keyed by the shared ticket secret,
  // truncated to 8 bytes. A valid ticket binds this peer (expiry checked
  // against unix_now); a forged, tampered or expired one is refused and
  // never seats. Residual, accepted: the ticket carries no bearer identity,
  // so a ticket sniffed within its 30 s TTL could be re-presented by a
  // second peer — the same plaintext-transport window the game plane
  // already accepts, closed by TLS at the edge.
  [[nodiscard]] std::vector<std::uint8_t> handle_launch(const std::string& peer_key, std::string_view raw) {
    if (!cfg_.require_launch_ticket) return bytes_of("ERR launch-not-required");
    const auto pit = peers_.find(peer_key);
    if (pit == peers_.end() || pit->second.user_id.empty()) return bytes_of("ERR sign-in-first");
    if (!cfg_.unix_now) return bytes_of("ERR launch-ticket"); // unreachable: the constructor refuses this config

    // Whitespace-split into exactly seven fields, each length-capped; the
    // whole remainder is bounded so a flood of junk costs one scan.
    if (raw.size() > 4 * kMaxLaunchFieldChars) return bytes_of("ERR launch-ticket");
    std::vector<std::string_view> fields;
    for (std::string_view rest = raw; !rest.empty();) {
      const auto b = rest.find_first_not_of(" \t\r\n");
      if (b == std::string_view::npos) break;
      rest.remove_prefix(b);
      const auto e = rest.find_first_of(" \t\r\n");
      fields.push_back(rest.substr(0, e == std::string_view::npos ? rest.size() : e));
      if (e == std::string_view::npos) break;
      rest.remove_prefix(e);
    }
    if (fields.size() != 7) return bytes_of("ERR launch-ticket");
    const auto bounded = [](std::string_view f) { return !f.empty() && f.size() <= kMaxLaunchFieldChars; };
    for (std::size_t i = 0; i < 4; ++i)
      if (!bounded(fields[i])) return bytes_of("ERR launch-ticket");
    const std::string_view session_id = fields[0];
    const std::string_view game_id = fields[2];

    std::uint64_t issued_at = 0;
    std::uint64_t expires_at = 0;
    if (!parse_u64(fields[4], issued_at) || !parse_u64(fields[5], expires_at))
      return bytes_of("ERR launch-ticket");

    // Expiry first (cheap, before any crypto): the window is exactly the
    // matchmake TTL and must still be open now.
    const std::uint64_t now_unix = static_cast<std::uint64_t>(cfg_.unix_now());
    if (expires_at - issued_at != kLaunchTicketTtlSec || now_unix >= expires_at || issued_at > now_unix)
      return bytes_of("ERR launch-ticket-expired");

    // The game binding is the host's own: a ticket for any other game never
    // seats here, whatever its MAC says.
    if (game_id != cfg_.schema.game_id) return bytes_of("ERR launch-ticket");

    // The MAC: 16 hex chars decoding to the 8-byte truncated HMAC over the
    // control plane's canonical text, compared in constant time.
    std::array<std::uint8_t, kLaunchMacHexChars / 2> presented{};
    if (fields[6].size() != kLaunchMacHexChars) return bytes_of("ERR launch-ticket");
    for (std::size_t i = 0; i < presented.size(); ++i) {
      const auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
      };
      const int hi = nibble(fields[6][2 * i]);
      const int lo = nibble(fields[6][2 * i + 1]);
      if (hi < 0 || lo < 0) return bytes_of("ERR launch-ticket");
      presented[i] = static_cast<std::uint8_t>((hi << 4) | lo);
    }
    const std::string canonical = std::string("poko-launch 1\n") + std::string(session_id) + '\n' +
                                  std::string(fields[1]) + '\n' + std::string(game_id) + '\n' +
                                  std::string(fields[3]) + '\n' + std::to_string(issued_at) + '\n' +
                                  std::to_string(expires_at) + '\n';
    const auto key = std::vector<std::uint8_t>(cfg_.ticket_secret.begin(), cfg_.ticket_secret.end());
    auto mac = net::hmac_sha256(key, reinterpret_cast<const std::uint8_t*>(canonical.data()), canonical.size());
    mac.resize(net::kHmacBytes);
    if (!net::constant_time_equal(mac.data(), presented.data(), mac.size()))
      return bytes_of("ERR launch-ticket");

    pit->second.launch_session_id = std::string(session_id);
    return bytes_of("OK LAUNCH");
  }

  // OD-2 D2: one failure into each active counter, then the generic reply.
  // A capped peer (per-key, or per-IP when the level is on) gets the same
  // reply — the cap must be indistinguishable from any other refusal (D2-c).
  // The reply is the only effect: no Peer record is created, erased or
  // altered.
  [[nodiscard]] std::vector<std::uint8_t> refuse_sign_in(const std::string& peer_key, const std::string& ip,
                                                         bool ip_cap_on, std::int64_t now_unix,
                                                         const char* reply) {
    if (ip_cap_on)
      count_sign_in_failure(sign_in_ip_failures_, ip, cfg_.sign_in_ip_max_failures, now_unix);
    count_sign_in_failure(sign_in_peer_failures_, peer_key, cfg_.sign_in_max_failures, now_unix);
    note_err(HostErrKind::sign_in);
    return bytes_of(reply);
  }

  // P6 D1: every explicit ERR refusal (well-formed verbs the host turns
  // down) funnels here so the rejected counter counts them in one place.
  [[nodiscard]] std::vector<std::uint8_t> err_reply(const char* text) {
    note_err(HostErrKind::rejected);
    return bytes_of(text);
  }

  [[nodiscard]] std::vector<std::uint8_t> handle_text(const std::string& peer_key, std::string_view text,
                                                      std::uint64_t now_sec) {
    // Leading whitespace is insignificant for every verb (tokenize skips it).
    while (!text.empty() &&
           (text.front() == ' ' || text.front() == '\t' || text.front() == '\n' || text.front() == '\r'))
      text.remove_prefix(1);
    // P3 D1: CHAT is the one conscious tokenizer exception - everything after
    // the verb is the message, so it must never pass through tokenize()'s
    // 8-token/128-char caps. Every other verb keeps the strict tokenizer.
    const auto verb_end = text.find_first_of(" \t\n\r");
    if (text.substr(0, verb_end) == "CHAT")
      return handle_chat(peer_key,
                         verb_end == std::string_view::npos ? std::string_view{} : text.substr(verb_end + 1));
    // OD-1 D1: same exception as CHAT - the credential after SIGNIN is a
    // ~1 KB JWS, so it must never pass through tokenize()'s caps.
    if (text.substr(0, verb_end) == "SIGNIN")
      return handle_sign_in(peer_key,
                            verb_end == std::string_view::npos ? std::string_view{} : text.substr(verb_end + 1));
    // P6 D3: same exception - a launch ticket's fields exceed the caps.
    if (text.substr(0, verb_end) == "LAUNCH")
      return handle_launch(peer_key,
                           verb_end == std::string_view::npos ? std::string_view{} : text.substr(verb_end + 1));
    const auto tok = tokenize(text);
    if (tok.empty()) {
      note_err(HostErrKind::malformed); // whitespace/over-long-token garbage: silence
      return {};
    }
    const std::string_view verb = tok[0];

    if (verb == "PING") return bytes_of("OK PONG");

    if (verb == "JOIN") {
      auto pit = peers_.find(peer_key);
      if (pit == peers_.end() || pit->second.user_id.empty()) return err_reply("ERR sign-in-first");
      Peer& p = pit->second;
      if (tok.size() < 2 || tok[1].empty() || tok[1].size() > 64) return err_reply("ERR request-id");
      std::uint32_t version = cfg_.game_version;
      if (tok.size() >= 3 && (!parse_u32(tok[2], version) || version == 0)) return err_reply("ERR version");

      // Idempotent: a JOIN from a peer already in a live session re-serves
      // its ticket, and a queued retry re-serves its position.
      if (p.session_id != 0 && sessions_.count(p.session_id) != 0) return join_reply(p);
      if (!p.queued_request_id.empty()) return queued_reply(p, now_sec);

      // P6 D3 (P0-6): seating requires a verified control-plane launch
      // ticket when the host runs behind one — a SIGNIN alone never seats.
      if (cfg_.require_launch_ticket && p.launch_session_id.empty()) return bytes_of("ERR launch-ticket");

      return join_new(p, peer_key, std::string(tok[1]), version, now_sec);
    }

    if (verb == "LEAVE") {
      auto pit = peers_.find(peer_key);
      if (pit == peers_.end() || (pit->second.session_id == 0 && pit->second.queued_request_id.empty()))
        return err_reply("ERR not-joined");
      leave(pit->second, peer_key);
      return bytes_of("OK LEAVE");
    }

    if (verb == "RECONNECT") {
      const auto pit = peers_.find(peer_key);
      if (pit == peers_.end() || pit->second.user_id.empty()) return err_reply("ERR sign-in-first");
      if (tok.size() < 3) return err_reply("ERR reconnect");
      std::uint32_t session_id = 0;
      std::uint64_t nonce = 0;
      if (!parse_u32(tok[1], session_id) || !parse_u64(tok[2], nonce)) return err_reply("ERR reconnect");
      return reconnect(peer_key, session_id, nonce, now_sec);
    }

    // P3 D1: opt in to the lobby fan-out. Pre-P3 clients (the C++
    // SessionClient among them) read every unframed payload as a verb
    // reply, so unsolicited pushes go only to peers that asked.
    if (verb == "WATCH") {
      auto pit = peers_.find(peer_key);
      if (pit == peers_.end() || pit->second.user_id.empty()) return err_reply("ERR sign-in-first");
      pit->second.subscribed = true; // idempotent
      return bytes_of("OK WATCH");
    }

    return err_reply("ERR unknown-command");
  }

  // P3 D1: lobby chat. Accepted messages queue one deep per peer and fan
  // out from the next tick, attributed to the sender's own uid.
  [[nodiscard]] std::vector<std::uint8_t> handle_chat(const std::string& peer_key, std::string_view raw) {
    const auto pit = peers_.find(peer_key);
    if (pit == peers_.end() || pit->second.user_id.empty()) return err_reply("ERR chat not-signed-in");
    std::string message = chat_sanitize(raw);
    if (message.empty()) return err_reply("ERR chat empty");
    if (message.size() > kMaxChatChars) return err_reply("ERR chat too-long");
    if (pending_chat_.count(peer_key) != 0) return err_reply("ERR chat rate-limited");
    pending_chat_.emplace(peer_key, PendingChat{pit->second.user_id, std::move(message)});
    return bytes_of("OK CHAT");
  }

  // Allocation pipeline (spec 07): rank ready slots, else wake a cold one,
  // else queue. The host owns every slot, so a wake completes on the next
  // tick.
  [[nodiscard]] std::vector<std::uint8_t> join_new(Peer& p, const std::string& peer_key,
                                                   std::string&& request_id, std::uint32_t version,
                                                   std::uint64_t now_sec) {
    allocator_.set_platform_ccu(registry_.platform_ccu(now_sec));
    std::vector<matchmaker::Slot> candidates;
    for (const auto id : slot_ids_) {
      const auto* s = registry_.find(slot_key(id));
      if (!s) continue;
      matchmaker::Slot c;
      c.id = id;
      switch (s->state) {
        case matchmaker::SlotRegistry::State::cold: c.state = matchmaker::Slot::State::cold; break;
        case matchmaker::SlotRegistry::State::waking: c.state = matchmaker::Slot::State::waking; break;
        case matchmaker::SlotRegistry::State::ready: c.state = matchmaker::Slot::State::ready; break;
        case matchmaker::SlotRegistry::State::full: c.state = matchmaker::Slot::State::full; break;
        case matchmaker::SlotRegistry::State::draining: c.state = matchmaker::Slot::State::draining; break;
        case matchmaker::SlotRegistry::State::dead: c.state = matchmaker::Slot::State::dead; break;
      }
      c.source = matchmaker::Slot::Source::platform;
      c.player_count = s->players;
      c.version = cfg_.game_version;
      c.rtt_ms = 0.0; // the demo host has no latency probe; ties break by id
      c.opted_in = true;
      candidates.push_back(c);
    }
    // Fill before spreading: a slot that already hosts a live session with a
    // free seat keeps its friends together, so two clients on one host land in
    // the same game instead of two single-player sessions.
    std::vector<std::uint32_t> affinity;
    for (const auto& [id, session] : sessions_) {
      if (session.version != version) continue;
      if (session.clients.size() >= matchmaker::SlotRegistry::kMaxPlayersPerSlot) continue;
      affinity.push_back(session.slot_id);
    }
    const auto d = allocator_.allocate(candidates, version, affinity);

    if (d.outcome == matchmaker::Matchmaker::Decision::Outcome::allocated_platform) {
      const auto a = registry_.admit(slot_key(d.slot_id), now_sec);
      if (a != matchmaker::SlotRegistry::Admit::admitted) return err_reply("ERR busy");
      attach(p, peer_key, d.slot_id, version, now_sec);
      return join_reply(p);
    }
    if (d.outcome == matchmaker::Matchmaker::Decision::Outcome::waking) {
      if (!registry_.begin_wake(slot_key(d.slot_id), now_sec)) {
        // Lost the race: the slot left Cold meanwhile, so join it if it is ready.
        const auto a = registry_.admit(slot_key(d.slot_id), now_sec);
        if (a != matchmaker::SlotRegistry::Admit::admitted) return err_reply("ERR busy");
        attach(p, peer_key, d.slot_id, version, now_sec);
        return join_reply(p);
      }
      return bytes_of("WAKING " + std::to_string(d.slot_id));
    }

    // Queued (no capacity, or version mismatch — the host serves one
    // version, so a mismatched request waits and expires per BAK-10).
    matchmaker::MatchQueue::Entry e;
    e.request_id = request_id;
    e.party_size = 1;
    e.enqueue_tick = now_sec;
    const auto q = queue_.enqueue(kRealm, e);
    if (q == matchmaker::MatchQueue::Enqueue::full) return err_reply("ERR queue-full");
    p.queued_request_id = std::move(request_id);
    queued_peer_[p.queued_request_id] = peer_key;
    p.version = version;
    return queued_reply(p, now_sec);
  }

  [[nodiscard]] std::vector<std::uint8_t> join_reply(const Peer& p) {
    std::uint64_t tick = 0;
    const auto it = sessions_.find(p.session_id);
    if (it != sessions_.end()) tick = it->second.game.authority().tick_number();
    return bytes_of("OK JOIN " + std::to_string(p.session_id) + " " + std::to_string(p.slot_id) + " " +
                    std::to_string(p.version) + " " + std::to_string(p.nonce) + " " + to_hex(p.frame_key) + " " +
                    std::to_string(tick));
  }

  [[nodiscard]] std::vector<std::uint8_t> queued_reply(const Peer& p, std::uint64_t now_sec) {
    const auto pos = queue_.position(kRealm, p.queued_request_id, now_sec);
    const auto eta = matchmaker::MatchQueue::eta_ticks(pos, 1, /*drain_per_tick=*/1.0);
    return bytes_of("QUEUED " + std::to_string(pos) + " " + std::to_string(eta));
  }

  // ---- game plane ---------------------------------------------------------

  // P6 D1: the silence path (unauthenticated/malformed peers get no reply)
  // still counts by class — the snapshot is the only trace it happened.
  [[nodiscard]] std::vector<std::uint8_t> silence(HostErrKind kind) {
    note_err(kind);
    return {};
  }

  void note_err(HostErrKind kind) { ++err_counts_[static_cast<std::size_t>(kind)]; }

  [[nodiscard]] std::vector<std::uint8_t> frame_err_reply(Peer& p, const char* text) {
    note_err(HostErrKind::rejected);
    return frame_reply(p, text);
  }

  [[nodiscard]] std::vector<std::uint8_t> handle_game_frame(const std::string& peer_key,
                                                            const std::uint8_t* data, std::size_t len) {
    auto pit = peers_.find(peer_key);
    if (pit == peers_.end() || pit->second.frame_key.empty()) return silence(HostErrKind::unauthenticated);
    Peer& p = pit->second;
    if (p.session_id == 0) return silence(HostErrKind::unauthenticated);
    const auto parsed =
        net::unpack_frame(std::vector<std::uint8_t>(data, data + len), p.frame_key, p.seen_seqs);
    if (!parsed.ok) return silence(HostErrKind::unauthenticated); // bad MAC, replay, or malformed: silence
    if (parsed.header.session_id != p.session_id) return silence(HostErrKind::unauthenticated);
    const std::string_view cmd(reinterpret_cast<const char*>(parsed.payload.data()), parsed.payload.size());
    const auto tok = tokenize(cmd);
    if (tok.empty()) return silence(HostErrKind::malformed);

    if (tok[0] == "INPUT") {
      std::uint32_t field_id = 0;
      std::int64_t value = 0;
      if (tok.size() < 3 || !parse_u32(tok[1], field_id) || !parse_i64(tok[2], value))
        return frame_err_reply(p, "ERR input");
      // D1 slot ownership: per-player fields (p<k>_*) accept writes only
      // from player slot k, and a client's seat is its authority client id.
      // A cross-slot write is refused here, like any authority violation.
      const std::uint32_t owner = player_slot_of_field(field_id);
      if (owner != 0 && owner != p.client_id) {
        if (auto sit = sessions_.find(p.session_id); sit != sessions_.end())
          sit->second.tick_rejected = true;
        return frame_reply(p, "ACK discarded " + std::to_string(field_id));
      }
      const auto result = propose(p, field_id, value);
      if (result.code == authority::ProposalResult::Code::unknown_field ||
          result.code == authority::ProposalResult::Code::unknown_client)
        return frame_reply(p, "ACK unknown " + std::to_string(field_id));
      // S3: accepted inputs are staged for the replay ring entry of the tick
      // that will apply them; a discarded proposal flips the rejection flag
      // so the viewer marks that tick red.
      if (auto sit = sessions_.find(p.session_id); sit != sessions_.end()) {
        if (result.code == authority::ProposalResult::Code::accepted)
          sit->second.pending_inputs.push_back({field_id, value, p.client_id});
        else
          sit->second.tick_rejected = true;
      }
      return frame_reply(p, std::string("ACK ") +
                                (result.code == authority::ProposalResult::Code::accepted ? "accepted "
                                                                                          : "discarded ") +
                                std::to_string(field_id));
    }
    // S4: gameplay → economy boundary. CHALLENGE returns the open 30 s
    // activity-proof challenge; FAUCET submits the client's proven activity
    // answer. A passing answer may complete the payout bucket, whose claim
    // is posted to the idempotent host ledger — the only mint path.
    if (tok[0] == "CHALLENGE") {
      auto sit = sessions_.find(p.session_id);
      if (sit == sessions_.end()) return silence(HostErrKind::unauthenticated);
      const std::uint64_t econ_ms =
          last_now_tick_ * 1000ull / std::max<std::uint32_t>(1, cfg_.tick_hz);
      const economy::Challenge* c = sit->second.faucet.issue(econ_ms);
      if (c == nullptr) return frame_reply(p, "ERR faucet bucket-full");
      std::string nonce_hex;
      static constexpr char kHex[] = "0123456789abcdef";
      for (const std::uint8_t b : c->nonce) {
        nonce_hex.push_back(kHex[b >> 4]);
        nonce_hex.push_back(kHex[b & 0x0f]);
      }
      return frame_reply(p, "OK CHALLENGE " + std::to_string(c->id) + " " + nonce_hex + " " +
                                std::to_string(c->issued_at) + " " + std::to_string(c->bucket));
    }
    if (tok[0] == "FAUCET") {
      // FAUCET <challenge_id> <kinds> <click_count> <click_seq>
      //        <timing_variance_ms> <displacement_milli>
      auto sit = sessions_.find(p.session_id);
      if (sit == sessions_.end()) return silence(HostErrKind::unauthenticated);
      std::uint64_t challenge_id = 0;
      std::uint32_t kinds = 0;
      std::uint32_t click_count = 0;
      std::uint64_t click_seq = 0;
      std::uint32_t timing_ms = 0;
      std::int64_t displacement_milli = 0;
      if (tok.size() < 7 || !parse_u64(tok[1], challenge_id) || !parse_u32(tok[2], kinds) ||
          !parse_u32(tok[3], click_count) || !parse_u64(tok[4], click_seq) ||
          !parse_u32(tok[5], timing_ms) || !parse_i64(tok[6], displacement_milli) ||
          displacement_milli < 0)
        return frame_reply(p, "ERR faucet");
      economy::ActivityResponse answer;
      answer.kinds = kinds;
      answer.click_count = click_count;
      answer.click_seq = click_seq;
      answer.timing_variance_ms = timing_ms;
      answer.displacement = static_cast<double>(displacement_milli) / 1000.0;
      const std::uint64_t econ_ms =
          last_now_tick_ * 1000ull / std::max<std::uint32_t>(1, cfg_.tick_hz);
      const economy::Verdict verdict = sit->second.faucet.respond(challenge_id, econ_ms, answer);
      if (verdict.counted) {
        if (const auto bit = sit->second.challenge_buckets.find(challenge_id);
            bit != sit->second.challenge_buckets.end()) {
          if (auto tx = sit->second.faucet.claim(bit->second, econ_ms)) (void)ledger_.post(*tx);
        }
      }
      return frame_reply(p, std::string("OK FAUCET counted=") + (verdict.counted ? "1" : "0") +
                                " score=" + std::to_string(verdict.score) +
                                " kinds=" + std::to_string(verdict.distinct_kinds) +
                                " err=" + std::string(economy::name(verdict.error)));
    }
    if (tok[0] == "STATE") {
      auto sit = sessions_.find(p.session_id);
      if (sit == sessions_.end()) return silence(HostErrKind::unauthenticated);
      return frame_reply(p, snapshot_payload(sit->second.game.authority().snapshot_for(p.client_id)));
    }
    return frame_err_reply(p, "ERR unknown-command");
  }

  [[nodiscard]] authority::ProposalResult propose(const Peer& p, std::uint32_t field_id, std::int64_t value) {
    auto sit = sessions_.find(p.session_id);
    if (sit == sessions_.end())
      return {authority::ProposalResult::Code::unknown_client, authority::Policy::server_owned};
    return sit->second.game.propose(p.client_id, field_id, value);
  }

  [[nodiscard]] std::vector<std::uint8_t> frame_reply(Peer& p, const std::string& text) {
    return make_frame(p, p.session_id, bytes_of(text));
  }

  [[nodiscard]] std::vector<std::uint8_t> frame_reply(Peer& p, std::vector<std::uint8_t> payload) {
    return make_frame(p, p.session_id, payload);
  }

  [[nodiscard]] std::vector<std::uint8_t> make_frame(Peer& p, std::uint32_t session_id,
                                                     const std::vector<std::uint8_t>& payload) {
    net::FrameHeader h;
    h.session_id = session_id;
    h.seq = p.out_seq++;
    if (!p.seen_seqs.empty()) h.ack = *std::max_element(p.seen_seqs.begin(), p.seen_seqs.end());
    h.ack_bits = ack_bits_of(p.seen_seqs, h.ack);
    h.priority = 1; // snapshots are priority traffic
    return net::pack_frame(h, payload, p.frame_key);
  }

  [[nodiscard]] static std::uint32_t ack_bits_of(const std::deque<std::uint32_t>& seen, std::uint32_t ack) {
    // M33: one pass over the window (up to 1,024 entries) instead of 32
    // std::find scans of it. Bit i means seq ack-1-i was seen; the unsigned
    // distance wraps exactly like the old ack-1-i did, and 0 is never a seq.
    std::uint32_t bits = 0;
    for (const std::uint32_t s : seen) {
      const std::uint32_t distance = ack - s;
      if (s != 0 && distance >= 1 && distance <= 32) bits |= (1u << (distance - 1));
    }
    return bits;
  }

  [[nodiscard]] static std::vector<std::uint8_t> snapshot_payload(const authority::Snapshot& snap) {
    std::string text = "SNAP " + std::to_string(snap.tick) + " " + to_hex_u64(snap.projected_hash) + " " +
                       std::to_string(snap.fields.size());
    char buf[48];
    for (const auto& f : snap.fields) {
      std::snprintf(buf, sizeof buf, " %u=%lld", static_cast<unsigned>(f.id), static_cast<long long>(f.value));
      text += buf;
    }
    return bytes_of(text);
  }

  // ---- session / registry plumbing ---------------------------------------

  // Join peer_key to (a new session on) slot_num and issue its ticket.
  void attach(Peer& p, const std::string& peer_key, std::uint32_t slot_num, std::uint32_t version,
              std::uint64_t now_sec) {
    HostSession* session = nullptr;
    for (auto& [id, s] : sessions_)
      if (s.slot_id == slot_num && s.version == version) { session = &s; break; }
    if (!session) {
      const auto id = static_cast<std::uint32_t>(next_session_id_++);
      session = &sessions_.try_emplace(id, id, slot_num, version, cfg_.schema, cfg_.economy_developer_id).first->second;
      session->physics.reset_rules(cfg_.physics_rules);
      matchmaker::ReconnectFlow::Session rs;
      rs.session_id = id;
      rs.slot_id = slot_num;
      rs.game_id = cfg_.schema.game_id;
      rs.version = version;
      rs.last_accepted_tick = now_sec;
      rs.active = true;
      reconnect_.register_session(rs);
    }
    auto cit = session->clients.find(peer_key);
    if (cit == session->clients.end()) {
      // The seat belongs to the user, not to the socket it arrived on: a
      // reconnecting player keeps the authority client (and entity) it had,
      // while a second player in the same session gets its own.
      std::uint32_t client_id = 0;
      if (!p.user_id.empty()) {
        const auto uit = session->user_clients.find(p.user_id);
        if (uit != session->user_clients.end()) client_id = uit->second;
      }
      if (client_id == 0) client_id = session->game.authority().add_client();
      if (!p.user_id.empty()) session->user_clients[p.user_id] = client_id;
      cit = session->clients.emplace(peer_key, client_id).first;
      ++joins_; // P6 D1: a new endpoint took a seat (reconnects included)
    }
    p.client_id = cit->second;
    p.session_id = session->session_id;
    p.slot_id = slot_num;
    p.version = version;
    if (!p.queued_request_id.empty()) queued_peer_.erase(p.queued_request_id);
    p.queued_request_id.clear();
    p.seen_seqs.clear();
    p.out_seq = 1;
    const auto ticket = signer_.issue(session->session_id, slot_num, version, now_sec, p.client_id,
                                      ++next_join_salt_);
    p.nonce = ticket.nonce;
    [[maybe_unused]] const bool nonce_recorded =
        reconnect_.record_issued_nonce(session->session_id, p.client_id, ticket.nonce);
    // The ticket MAC is per session (same second, same slot -> same MAC),
    // so each client's frame key mixes in its own client id: two clients
    // can never share a key, and a reconnecting client gets a fresh one.
    p.frame_key = derive_frame_key(ticket.mac, session->session_id, p.client_id, ticket.nonce);
    // P3 D1: holding a seat is the in-game presence state.
    if (!p.user_id.empty()) queue_presence(p.user_id, "in-game", cfg_.schema.game_id, slot_num);
  }

  [[nodiscard]] static std::vector<std::uint8_t> derive_frame_key(const std::array<std::uint8_t, 16>& mac,
                                                                  std::uint32_t session_id,
                                                                  std::uint32_t client_id,
                                                                  std::uint64_t nonce) {
    std::array<std::uint8_t, 16> material{};
    for (int i = 0; i < 4; ++i) material[static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(session_id >> (8 * i));
    for (int i = 0; i < 4; ++i) material[4 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(client_id >> (8 * i));
    for (int i = 0; i < 8; ++i) material[8 + static_cast<std::size_t>(i)] = static_cast<std::uint8_t>(nonce >> (8 * i));
    const std::vector<std::uint8_t> key_material(material.begin(), material.end());
    auto key = net::hmac_sha256(std::vector<std::uint8_t>(mac.begin(), mac.end()), key_material.data(),
                                key_material.size());
    key.resize(16);
    return key;
  }

  // M37: the one place an endpoint leaves a session. keep_seat drops only
  // the socket for a signed-in user, so a RECONNECT gets the same authority
  // client back; an anonymous endpoint has no user to wait for, so it always
  // gives its client up. keep_seat=false is a real LEAVE.
  static void detach_endpoint(HostSession& s, const std::string& peer_key, const std::string& user_id,
                              std::uint32_t client_id, bool keep_seat) {
    s.clients.erase(peer_key);
    if (keep_seat && !user_id.empty()) return;
    if (client_id != 0) s.game.authority().remove_client(client_id);
    if (!user_id.empty()) s.user_clients.erase(user_id);
  }

  void leave(Peer& p, const std::string& peer_key) {
    const std::string user_id = p.user_id;
    if (p.session_id != 0) {
      ++leaves_; // P6 D1: an endpoint gave its seat up through LEAVE
      bool last_client = true;
      auto sit = sessions_.find(p.session_id);
      if (sit != sessions_.end()) {
        detach_endpoint(sit->second, peer_key, user_id, p.client_id, /*keep_seat=*/false);
        if (sit->second.clients.empty()) {
          reconnect_.end_session(sit->first);
          sessions_.erase(sit);
        } else {
          last_client = false;  // another client still occupies the seat
        }
      }
      // Release only when the session died: a second client leaving must not
      // free a seat the remaining client is still using.
      if (last_client) {
        [[maybe_unused]] const bool released = registry_.release(slot_key(p.slot_id)); // false = already free
      }
    }
    if (!p.queued_request_id.empty()) {
      queued_peer_.erase(p.queued_request_id);
      [[maybe_unused]] const bool dequeued = queue_.remove(kRealm, p.queued_request_id);
    }
    p = Peer{};
    p.user_id = user_id; // keep the signed-in record, drop the session
    // P3 D1: the seat is gone but the sign-in record stays - online, not
    // offline (a queued departure dedupes to no transition at all).
    if (!user_id.empty()) queue_presence(user_id, "online", "", 0);
  }

  // Reconnect requires an authenticated user, that user's authority
  // client in the session, and the exact outstanding nonce for that client.
  [[nodiscard]] std::vector<std::uint8_t> reconnect(const std::string& peer_key, std::uint32_t session_id,
                                                    std::uint64_t nonce, std::uint64_t now_sec) {
    const auto peer_it = peers_.find(peer_key);
    if (peer_it == peers_.end() || peer_it->second.user_id.empty()) return err_reply("ERR reconnect");
    const std::string user = peer_it->second.user_id;

    std::uint32_t seat = 0;
    const auto sit = sessions_.find(session_id);
    if (sit != sessions_.end()) {
      const auto uit = sit->second.user_clients.find(user);
      if (uit != sit->second.user_clients.end()) seat = uit->second;
    }
    if (seat == 0) return err_reply("ERR reconnect");

    const auto r = reconnect_.reconnect(session_id, nonce, now_sec, seat);
    if (r.kind != matchmaker::ReconnectFlow::Result::Kind::reconnected) return err_reply("ERR reconnect");

    // Only this user's earlier endpoint loses the session (the client moved
    // devices); other players and their authority clients keep their seats.
    for (auto it = peers_.begin(); it != peers_.end();) {
      if (it->first != peer_key && it->second.session_id == session_id && it->second.user_id == user) {
        auto session_it = sessions_.find(session_id);
        if (session_it != sessions_.end())
          detach_endpoint(session_it->second, it->first, user, it->second.client_id, /*keep_seat=*/true);
        it = peers_.erase(it);
      } else {
        ++it;
      }
    }

    const std::uint32_t slot_num = r.ticket.slot_id;
    const std::uint32_t version = r.ticket.version;
    if (sessions_.count(session_id) == 0) {
      // The host restarted since the drop: rebuild the session from the
      // schema at the reconnect flow's slot, keeping the same session id.
      next_session_id_ = std::max<std::uint64_t>(next_session_id_, session_id + 1);
      sessions_.try_emplace(session_id, session_id, slot_num, version, cfg_.schema,
                            cfg_.economy_developer_id)
          .first->second.physics.reset_rules(cfg_.physics_rules);
    }
    Peer& p = peer_it->second;
    attach(p, peer_key, slot_num, version, now_sec);
    const auto it = sessions_.find(session_id);
    const auto resume = it == sessions_.end() ? 0 : it->second.game.authority().tick_number();
    return bytes_of("OK RECONNECT " + std::to_string(session_id) + " " + std::to_string(slot_num) + " " +
                    std::to_string(version) + " " + std::to_string(p.nonce) + " " + to_hex(p.frame_key) + " " +
                    std::to_string(resume));
  }

  // Capacity wake pulls the next queue entries (BAK-10): seats freed by a
  // departure (or a newly added slot) admit queued players and push their
  // JOIN reply from the tick, so the client never re-polls.
  void drain_queue(std::vector<Outgoing>& out, std::uint64_t now_sec) {
    std::uint32_t free_seats = 0;
    for (const auto id : slot_ids_) {
      const auto* s = registry_.find(slot_key(id));
      if (s && s->state == matchmaker::SlotRegistry::State::ready)
        free_seats += matchmaker::SlotRegistry::kMaxPlayersPerSlot - s->players;
    }
    if (free_seats == 0) return;
    for (const auto& e : queue_.pull(kRealm, free_seats, now_sec)) {
      const auto qit = queued_peer_.find(e.request_id);
      if (qit == queued_peer_.end()) continue; // departed while queued
      const std::string key = qit->second;
      queued_peer_.erase(qit);
      const auto pit = peers_.find(key);
      if (pit == peers_.end()) continue;
      Peer* p = &pit->second;
      if (p->queued_request_id != e.request_id || p->user_id.empty()) continue; // departed while queued

      std::uint32_t target = 0;
      for (const auto id : slot_ids_) {
        const auto* s = registry_.find(slot_key(id));
        if (s && s->state == matchmaker::SlotRegistry::State::ready &&
            s->players < matchmaker::SlotRegistry::kMaxPlayersPerSlot) { target = id; break; }
      }
      if (target == 0) continue;
      if (registry_.admit(slot_key(target), now_sec) != matchmaker::SlotRegistry::Admit::admitted) continue;
      const auto version = p->version == 0 ? cfg_.game_version : p->version;
      attach(*p, key, target, version, now_sec);
      out.push_back({key, join_reply(*p)});
    }
  }

  // ---- P3 D1: chat relay + presence ---------------------------------------

  // Trim, strip control characters, re-trim: the relayed message is one
  // printable line.
  static std::string chat_sanitize(std::string_view raw) {
    std::string stripped;
    stripped.reserve(raw.size());
    for (const char c : raw)
      if (static_cast<unsigned char>(c) >= 0x20 && c != '\x7f') stripped.push_back(c);
    const auto b = stripped.find_first_not_of(" \t");
    if (b == std::string::npos) return {};
    const auto e = stripped.find_last_not_of(" \t");
    return stripped.substr(b, e - b + 1);
  }

  // Presence transitions dedupe against the current table; offline erases
  // the entry (the worker's TTL table is the query path, not this map).
  void queue_presence(const std::string& user_id, std::string state, std::string game_id,
                      std::uint32_t slot_id) {
    const auto it = presence_.find(user_id);
    if (state == "offline") {
      if (it == presence_.end()) return; // already offline: no transition
      pending_presence_.push_back(PresenceEvent{user_id, "offline", {}, 0});
      presence_.erase(it);
      return;
    }
    if (it != presence_.end() && it->second.state == state && it->second.game_id == game_id &&
        it->second.slot_id == slot_id)
      return; // no transition
    pending_presence_.push_back(PresenceEvent{user_id, state, game_id, slot_id});
    presence_[user_id] = PresenceEntry{std::move(state), std::move(game_id), slot_id};
  }

  // One drain per tick: fan PRESENCE lines to every WATCHing signed-in peer
  // and push every transition to the control plane, then the 20-second
  // refresh of the whole table (the slot-heartbeat cadence).
  void drain_presence(std::vector<Outgoing>& out, std::uint64_t now_sec) {
    for (const auto& event : pending_presence_) {
      fanout(presence_line(event), out);
      if (presence_pusher_ != nullptr) presence_pusher_->push(event);
    }
    pending_presence_.clear();
    if (presence_pusher_ == nullptr || now_sec - last_presence_refresh_sec_ < kPresenceRefreshSec) return;
    last_presence_refresh_sec_ = now_sec;
    for (const auto& [user, entry] : presence_)
      presence_pusher_->push(PresenceEvent{user, entry.state, entry.game_id, entry.slot_id});
  }

  void drain_chat(std::vector<Outgoing>& out) {
    for (const auto& entry : pending_chat_)
      fanout("CHAT " + entry.second.user_id + " " + entry.second.message, out);
    pending_chat_.clear();
  }

  // Lobby-wide fan-out: one datagram to every signed-in WATCHing peer.
  void fanout(const std::string& text, std::vector<Outgoing>& out) {
    for (const auto& [key, peer] : peers_)
      if (!peer.user_id.empty() && peer.subscribed) out.push_back(Outgoing{key, bytes_of(text)});
  }

  static std::string presence_line(const PresenceEvent& e) {
    std::string line = "PRESENCE " + e.user_id + " " + e.state;
    if (e.state == "in-game") line += " " + e.game_id;
    return line;
  }

  // ---- small helpers ------------------------------------------------------

  // Plain decimal string: ReconnectFlow looks slots up with
  // std::to_string(session.slot_id), so the key must match that form.
  [[nodiscard]] static std::string slot_key(std::uint32_t numeric_id) {
    return std::to_string(numeric_id);
  }

  // D1: per-player field names are p<k>_<stat> for player slot k in 1..4
  // (p1_x, p1_z, p1_yaw, p1_score, ...). Every other field is shared.
  [[nodiscard]] static std::uint32_t player_slot_of_name(const std::string& name) {
    if (name.size() < 4 || name[0] != 'p' || name[1] < '1' || name[1] > '4' || name[2] != '_')
      return 0;
    return static_cast<std::uint32_t>(name[1] - '0');
  }

  // The owning player slot of a field id, or 0 when the field is shared.
  [[nodiscard]] std::uint32_t player_slot_of_field(std::uint32_t field_id) const {
    return field_id < field_player_slot_.size() ? field_player_slot_[field_id] : 0;
  }

  static std::vector<std::string_view> tokenize(std::string_view s) {
    std::vector<std::string_view> out;
    std::size_t i = 0;
    while (i < s.size() && out.size() < 8) {
      while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r')) ++i;
      const std::size_t start = i;
      while (i < s.size() && s[i] != ' ' && s[i] != '\t' && s[i] != '\n' && s[i] != '\r') ++i;
      if (i > start) {
        if (i - start > 128) return {}; // over-long token: treat as garbage
        out.push_back(s.substr(start, i - start));
      }
    }
    return out;
  }

  static bool parse_u32(std::string_view s, std::uint32_t& out) {
    if (s.empty() || s.size() > 10) return false;
    std::uint64_t v = 0;
    for (const char c : s) {
      if (c < '0' || c > '9') return false;
      v = v * 10 + static_cast<std::uint64_t>(c - '0');
      if (v > 0xFFFFFFFFULL) return false;
    }
    out = static_cast<std::uint32_t>(v);
    return true;
  }

  static bool parse_u64(std::string_view s, std::uint64_t& out) {
    if (s.empty() || s.size() > 20) return false;
    std::uint64_t v = 0;
    for (const char c : s) {
      if (c < '0' || c > '9') return false;
      const std::uint64_t d = static_cast<std::uint64_t>(c - '0');
      if (v > (0xFFFFFFFFFFFFFFFFULL - d) / 10) return false;
      v = v * 10 + d;
    }
    out = v;
    return true;
  }

  static bool parse_i64(std::string_view s, std::int64_t& out) {
    bool negative = false;
    if (!s.empty() && (s[0] == '-' || s[0] == '+')) {
      negative = s[0] == '-';
      s.remove_prefix(1);
    }
    std::uint64_t v = 0;
    if (!parse_u64(s, v)) return false;
    if (negative) {
      if (v > 0x8000000000000000ULL) return false;
      out = v == 0x8000000000000000ULL ? (std::numeric_limits<std::int64_t>::min)()
                                       : -static_cast<std::int64_t>(v);
    } else {
      if (v > 0x7FFFFFFFFFFFFFFFULL) return false;
      out = static_cast<std::int64_t>(v);
    }
    return true;
  }

  static std::vector<std::uint8_t> bytes_of(std::string_view s) { return {s.begin(), s.end()}; }

  static std::string to_hex(const std::vector<std::uint8_t>& bytes) {
    static const char* kHex = "0123456789abcdef";
    std::string out;
    out.reserve(bytes.size() * 2);
    for (const auto b : bytes) {
      out.push_back(kHex[b >> 4]);
      out.push_back(kHex[b & 0xF]);
    }
    return out;
  }

  static std::string to_hex_u64(std::uint64_t v) {
    static const char* kHex = "0123456789abcdef";
    std::string out(16, '0');
    for (int i = 15; i >= 0; --i) {
      out[static_cast<std::size_t>(i)] = kHex[v & 0xF];
      v >>= 4;
    }
    return out;
  }

  HostConfig cfg_;
  matchmaker::SlotRegistry registry_;
  matchmaker::MatchQueue queue_;
  matchmaker::TicketSigner signer_;
  matchmaker::ReconnectFlow reconnect_;
  matchmaker::Matchmaker allocator_;
  // Account persistence is chosen by environment (POKO_PG_CONNECTION): set ->
  // Postgres (durable, P2); unset -> in-memory (local dev / CI, pre-P2 shape).
  identity::AccountStoreSelector accounts_;
  identity::SignInService sign_in_{accounts_.store()};
  // OD-1 D1: set only when cfg_ carries a full Firebase verification config;
  // otherwise handle_sign_in fails every attempt closed.
  std::optional<identity::FirebaseTokenVerifier> token_verifier_;
  std::vector<std::uint32_t> slot_ids_;
  std::uint64_t next_session_id_;
  std::uint64_t next_join_salt_ = 0;
  std::map<std::string, Peer> peers_;
  std::map<std::string, std::string> queued_peer_; // request id -> peer key
  std::map<std::uint32_t, HostSession> sessions_;
  economy::Ledger ledger_;
  HostRuleRunner rule_runner_;
  std::uint32_t score_field_id_ = 0;
  std::uint32_t cube_x_field_id_ = 0;
  std::uint32_t cube_y_field_id_ = 0;
  std::array<std::uint32_t, 4> slot_x_field_{};
  std::array<std::uint32_t, 4> slot_z_field_{};
  std::array<std::uint32_t, 4> slot_score_field_{};
  std::vector<std::uint32_t> field_player_slot_; // per field id: owning player slot, 0 = shared

  // P3 D1: user-keyed presence (the slot registry stays identity-free by
  // design), the per-tick transition queue and the one-deep per-peer chat
  // queue. The pusher is not owned: main.cpp installs the real one.
  std::map<std::string, PresenceEntry> presence_;
  std::deque<PresenceEvent> pending_presence_;
  std::map<std::string, PendingChat> pending_chat_;
  // OD-2 D2: SIGNIN failure counters, keyed per peer_key and per IP (the
  // per-IP map is unused while sign_in_ip_max_failures == 0).
  std::map<std::string, SignInFailureEntry> sign_in_peer_failures_;
  std::map<std::string, SignInFailureEntry> sign_in_ip_failures_;
  PresencePusher* presence_pusher_ = nullptr;
  std::uint64_t last_presence_refresh_sec_ = 0;

  // P6 D1: the cumulative counters stats_snapshot() renders. Joins count
  // endpoints seated (attach, reconnects included), leaves count LEAVE
  // departures; disconnects and seat expiry stay visible through the live
  // sessions/peers/ccu fields instead of double-counting here.
  std::uint64_t ticks_ = 0;
  std::uint64_t last_now_tick_ = 0; // caller's now_tick at the last tick(): economy clock
  std::uint64_t joins_ = 0;
  std::uint64_t leaves_ = 0;
  std::array<std::uint64_t, kHostErrKinds> err_counts_{};
  std::array<std::uint64_t, kTickHistBuckets> tick_ms_hist_{};
};

} // namespace poko::host

#endif
