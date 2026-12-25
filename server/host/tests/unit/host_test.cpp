// DEMO-01 acceptance: the host wraps all four server libraries into one
// protocol state machine. Driven without a socket: every call takes server
// time, so the test is deterministic. Covers sign-in gating, allocation,
// queued-then-drained admission, the tick broadcast both clients agree on,
// authority policy over framed INPUT, frame rejection (wrong key, replay,
// garbage), seat release on LEAVE, and reconnect (new endpoint, reused
// nonce refused, ended session refused).
#include "poko/host/host.hpp"

#include "poko/net/frame.hpp"
#include "support/test_tokens.hpp"

#include <deque>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

namespace {

int errors = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    ++errors;
    std::cerr << "FAIL: " << what << "\n";
  }
}

void eq(const std::string& actual, const std::string& expected, const char* what) {
  if (actual != expected) {
    ++errors;
    std::cerr << "FAIL: " << what << "\n  expected: " << expected << "\n  actual:   " << actual << "\n";
  }
}

void starts_with(const std::string& actual, const std::string& prefix, const char* what) {
  if (actual.rfind(prefix, 0) != 0) {
    ++errors;
    std::cerr << "FAIL: " << what << "\n  expected prefix: " << prefix << "\n  actual: " << actual << "\n";
  }
}

using Bytes = std::vector<std::uint8_t>;

std::string text(const Bytes& b) { return {b.begin(), b.end()}; }

std::string send(poko::host::HostServer& host, const std::string& peer, const std::string& cmd, std::uint64_t now) {
  const Bytes cmd_bytes(cmd.begin(), cmd.end());
  return text(host.handle_datagram(peer, cmd_bytes.data(), cmd_bytes.size(), now));
}

// OD-1 D1: sign in a peer with a token from the test issuer. The token's sub
// IS the old fake-uid fixture string, so every existing assertion keeps its
// u-ids; only the wire credential changed.
std::string sign_in_as(poko::host::HostServer& host, const std::string& peer, const std::string& sub,
                       std::uint64_t now = 0) {
  return send(host, peer, "SIGNIN " + poko::test_tokens::make_token(sub), now);
}

std::vector<std::string> words(const std::string& s) {
  std::vector<std::string> out;
  std::size_t i = 0;
  while (i < s.size()) {
    while (i < s.size() && s[i] == ' ') ++i;
    std::size_t b = i;
    while (i < s.size() && s[i] != ' ') ++i;
    if (i > b) out.push_back(s.substr(b, i - b));
  }
  return out;
}

// A client-side frame builder/sender over the host's protocol.
struct Client {
  std::string peer;
  std::vector<std::uint8_t> key;
  std::uint32_t session_id = 0;
  std::uint32_t next_seq = 1;
  std::deque<std::uint32_t> seen;

  void adopt_ticket(const std::vector<std::string>& w) {
    // OK JOIN <session> <slot> <version> <nonce> <key_hex> <tick>
    session_id = static_cast<std::uint32_t>(std::stoul(w[2]));
    key.clear();
    for (std::size_t i = 0; i + 1 < w[6].size(); i += 2)
      key.push_back(static_cast<std::uint8_t>(std::stoul(w[6].substr(i, 2), nullptr, 16)));
  }

  Bytes frame(const std::string& payload) {
    poko::net::FrameHeader h;
    h.session_id = session_id;
    h.seq = next_seq++;
    h.priority = 0;
    return poko::net::pack_frame(h, Bytes(payload.begin(), payload.end()), key);
  }

  // Returns the reply payload text ("" for silence).
  std::string send_frame(poko::host::HostServer& host, const Bytes& bytes, std::uint64_t now) {
    const auto reply = host.handle_datagram(peer, bytes.data(), bytes.size(), now);
    if (reply.empty()) return {};
    const auto parsed = poko::net::unpack_frame(reply, key, seen);
    if (!parsed.ok) return "<unparseable>";
    return text(parsed.payload);
  }

  std::string snap(const std::vector<poko::host::Outgoing>& out) {
    for (const auto& frame : out) {
      if (frame.peer_key != peer) continue;
      const auto parsed = poko::net::unpack_frame(frame.bytes, key, seen);
      if (parsed.ok) return text(parsed.payload);
    }
    return {};
  }
};

// P3 D1: recording fake for the presence pusher - the host stays
// socket-free and the test asserts on the transitions it saw.
struct FakePusher : poko::host::PresencePusher {
  std::vector<poko::host::PresenceEvent> events;

  void push(const poko::host::PresenceEvent& event) override { events.push_back(event); }
  void clear() { events.clear(); }
  bool saw(const std::string& user, const std::string& state) const {
    for (const auto& e : events)
      if (e.user_id == user && e.state == state) return true;
    return false;
  }
  std::size_t for_user(const std::string& user) const {
    std::size_t n = 0;
    for (const auto& e : events)
      if (e.user_id == user) ++n;
    return n;
  }
};

// Collects the CHAT/PRESENCE lines a tick fan-out delivered to `peer`.
std::vector<std::string> fanout_lines(const std::vector<poko::host::Outgoing>& out,
                                      const std::string& peer) {
  std::vector<std::string> lines;
  for (const auto& o : out)
    if (o.peer_key == peer) lines.push_back(text(o.bytes));
  return lines;
}

std::unique_ptr<poko::host::HostServer> make_host(std::uint32_t slots, std::uint64_t first_session_id = 1) {
  poko::host::HostConfig cfg;
  cfg.tick_hz = 1; // seconds are ticks: easy deterministic time
  cfg.ticket_secret = "demo-secret";
  // OD-1 D1: the deterministic test issuer — real-shape tokens, HMAC-signed;
  // the host's verifier runs its full claim/structure logic on them.
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "demo schema parses");
  auto host = std::make_unique<poko::host::HostServer>(std::move(cfg), first_session_id);
  for (std::uint32_t i = 1; i <= slots; ++i) check(host->add_slot(i, 0), "slot registered");
  return host;
}

void test_sign_in_and_gates() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  eq(sign_in_as(host, "a:1", "alice-fb"), "OK SIGNIN u-000000000001", "sign-in mints u-1");
  eq(sign_in_as(host, "a:1", "alice-fb"), "OK SIGNIN u-000000000001", "sign-in idempotent");
  eq(sign_in_as(host, "b:1", "bob-fb"), "OK SIGNIN u-000000000002", "second account u-2");
  eq(send(host, "c:1", "SIGNIN", 0), "ERR missing-uid", "empty credential refused");
  eq(send(host, "c:1", "SIGNIN ", 0), "ERR missing-uid", "whitespace-only credential refused");
  eq(send(host, "a:1", "PING", 0), "OK PONG", "ping");

  // Unauthenticated and unsigned-in peers are refused at the gate.
  eq(send(host, "d:1", "JOIN req-1", 0), "ERR sign-in-first", "join before sign-in refused");
  const auto peers_before_reconnect = host.peer_count();
  eq(send(host, "d:1", "RECONNECT 1 1", 0), "ERR sign-in-first", "reconnect before sign-in refused");
  check(host.peer_count() == peers_before_reconnect, "anonymous reconnect does not create a peer record");
  const Bytes junk{0x15, 0, 1, 2, 3};
  check(host.handle_datagram("d:1", junk.data(), junk.size(), 0).empty(), "game frame from unknown peer silenced");
}

void test_join_two_clients_and_tick_broadcast() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  sign_in_as(host, "b:1", "bob-fb", 0);

  const auto ra = send(host, "a:1", "JOIN req-a-1", 1);
  starts_with(ra, "OK JOIN ", "alice allocated");
  auto wa = words(ra);
  check(wa.size() == 8 && wa[2] == "1" && wa[3] == "1" && wa[4] == "1",
        "join reply: session 1 slot 1 version 1");
  check(wa[5] != "0" && wa[6].size() == 32, "join reply carries a nonce and a 16-byte key");

  Client a;
  a.peer = "a:1";
  a.adopt_ticket(wa);
  const auto rb = send(host, "b:1", "JOIN req-b-1", 1);
  starts_with(rb, "OK JOIN ", "bob allocated");
  Client b;
  b.peer = "b:1";
  b.adopt_ticket(words(rb));
  check(a.session_id == b.session_id, "both clients share the session");
  check(a.key != b.key, "per-client frame keys differ");
  check(host.session_count() == 1, "one session hosts both");
  check(host.slot_players(1) == 2, "registry counts two seats");

  // Idempotent re-join re-serves the same ticket.
  eq(send(host, "a:1", "JOIN req-a-1", 1), ra, "re-join re-serves the ticket");

  // One tick: both clients receive the identical snapshot frame.
  const auto tick2 = host.tick(2);
  const auto sa = a.snap(tick2);
  const auto sb = b.snap(tick2);
  starts_with(sa, "SNAP ", "alice receives a snapshot");
  eq(sb, sa, "both clients agree on the tick broadcast");
  check(words(sa).size() == 24, "snapshot carries all twenty schema fields");
  eq(words(sa)[1], "2", "snapshot tick is 2 after the second commit");
}

void test_authority_policy_over_frames() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));

  eq(a.send_frame(host, a.frame("INPUT 1 42"), 1), "ACK accepted 1", "validated field accepts 42");
  eq(a.send_frame(host, a.frame("INPUT 4 99"), 1), "ACK discarded 4", "server-owned field 4 (score) is discarded");
  eq(a.send_frame(host, a.frame("INPUT 21 1"), 1), "ACK discarded 21",
     "out-of-range field 21 is discarded (spec 05 trap 0x0D)");
  eq(a.send_frame(host, a.frame("INPUT 1 notanumber"), 1), "ERR input", "malformed value refused");
  eq(a.send_frame(host, a.frame("NOTHING"), 1), "ERR unknown-command", "unknown game verb refused");

  const auto snap = a.snap(host.tick(2));
  const auto w = words(snap);
  check(w.size() == 24 && w[4] == "1=42", "committed snapshot carries the accepted proposal");
  check(w[7] == "4=0", "discarded proposal never moved the server-owned field");

  const Bytes replay = a.frame("INPUT 1 7"); // exact bytes
  eq(a.send_frame(host, replay, 2), "ACK accepted 1", "fresh frame accepted");
  eq(a.send_frame(host, replay, 2), "", "the same bytes replayed are silenced");

  Bytes forged = a.frame("INPUT 1 8");
  forged.back() = static_cast<std::uint8_t>(forged.back() ^ 0xFF); // break the MAC only
  eq(a.send_frame(host, forged, 2), "", "frame with a bad MAC is silenced");

  starts_with(a.send_frame(host, a.frame("STATE"), 2), "SNAP ", "STATE serves the current snapshot");
}

// D1: per-player fields are slot-owned. A client's seat is its authority
// client id, so the first joiner owns p1_*, the second p2_*. A cross-slot
// write is refused like any authority violation and never reaches the
// authority, while ids 1-2 (cube_x, cube_y) stay shared exactly as before.
void test_slot_ownership() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  sign_in_as(host, "b:1", "bob-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));
  Client b;
  b.peer = "b:1";
  b.adopt_ticket(words(send(host, "b:1", "JOIN req-b-1", 1)));
  check(a.session_id == b.session_id, "ownership: both clients share the session");

  // Wire compatibility: ids 1 and 2 are still the shared cube fields.
  eq(a.send_frame(host, a.frame("INPUT 1 42"), 1), "ACK accepted 1", "cube_x is still field 1");
  eq(b.send_frame(host, b.frame("INPUT 2 7"), 1), "ACK accepted 2", "cube_y is still field 2");

  // Each seat writes its own per-player fields (ids 5-8 are p1_*, 9-12 p2_*).
  eq(a.send_frame(host, a.frame("INPUT 5 10"), 1), "ACK accepted 5", "seat 1 writes p1_x (field 5)");
  eq(a.send_frame(host, a.frame("INPUT 7 -90"), 1), "ACK accepted 7", "seat 1 writes p1_yaw (field 7)");
  eq(b.send_frame(host, b.frame("INPUT 9 20"), 1), "ACK accepted 9", "seat 2 writes p2_x (field 9)");

  // Cross-slot writes are refused before the authority sees them.
  eq(b.send_frame(host, b.frame("INPUT 5 99"), 1), "ACK discarded 5",
     "seat 2 cannot write seat 1's p1_x");
  eq(b.send_frame(host, b.frame("INPUT 8 1"), 1), "ACK discarded 8", "seat 2 cannot write p1_score");
  eq(a.send_frame(host, a.frame("INPUT 10 3"), 1), "ACK discarded 10", "seat 1 cannot write p2_z");

  // The committed snapshot carries every occupied slot and none of the
  // refused values.
  const auto snap = a.snap(host.tick(2));
  const auto w = words(snap);
  check(w.size() == 24, "ownership snapshot carries all twenty schema fields");
  eq(w[8], "5=10", "p1_x kept seat 1's accepted value");
  eq(w[11], "8=0", "p1_score was never written by seat 2");
  eq(w[12], "9=20", "p2_x kept seat 2's accepted value");
  eq(w[13], "10=0", "p2_z was never written by seat 1");
}

void test_leave_and_seat_release() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "OK JOIN 1 ", "joined session 1");
  check(host.slot_players(1) == 1, "one seat taken");

  eq(send(host, "a:1", "LEAVE", 2), "OK LEAVE", "leave accepted");
  check(host.session_count() == 0, "last departure ends the session");
  check(host.slot_players(1) == 0, "seat released");
  eq(send(host, "a:1", "LEAVE", 2), "ERR not-joined", "double leave refused");

  // Re-join after leaving works and starts a fresh session.
  starts_with(send(host, "a:1", "JOIN req-a-2", 2), "OK JOIN 2 ", "re-join mints session 2");
}

void test_queue_then_drain() {
  auto host_up = make_host(0); // no capacity: the request must queue
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "QUEUED 1 ", "no slots: queued at 1");
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "QUEUED 1 ", "queued retry is idempotent");
  check(host.queue_depth(1) == 1, "queue depth is 1");

  check(host.tick(1).empty(), "no seats: the queue does not drain");
  check(host.add_slot(1, 2), "capacity arrives");
  const auto out = host.tick(2);
  std::string pushed;
  std::string pushed_to;
  for (const auto& frame : out) {
    if (text(frame.bytes).rfind("OK JOIN ", 0) == 0) { pushed = text(frame.bytes); pushed_to = frame.peer_key; }
  }
  eq(pushed_to, "a:1", "drain pushes the ticket to the queued peer");
  starts_with(pushed, "OK JOIN ", "the pushed reply is the ticket");
  check(out.size() == 2, "drain emits the ticket plus the first snapshot");
  check(host.queue_depth(2) == 0 && host.session_count() == 1, "drained into a live session");
}

void test_disconnected_session_expiry_releases_seat() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "OK JOIN 1 ", "joined reserved session");
  host.peer_disconnected("a:1");
  check(host.session_clients(1) == 0, "dropped endpoint leaves no live session client");
  check(host.slot_players(1) == 1, "seat stays reserved during the reconnect window");

  (void)host.tick(31);
  check(host.slot_players(1) == 1, "seat remains reserved at the reconnect boundary");
  (void)host.tick(32);
  check(host.slot_players(1) == 0, "expired reconnect reservation releases the seat");
  check(host.session_count() == 0, "expired disconnected session is removed");
}

void test_reconnect() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  const auto w = words(send(host, "a:1", "JOIN req-a-1", 1));
  const std::string session = w[2];
  const std::string nonce = w[5];

  // RECONNECT is authenticated and bound to both the user and the exact
  // outstanding nonce. Neither another user nor a made-up nonce can evict
  // the live endpoint or consume Alice's credential.
  sign_in_as(host, "x:1", "bob-fb", 2);
  eq(send(host, "x:1", "RECONNECT " + session + " " + nonce, 3), "ERR reconnect",
     "another signed-in user cannot steal the session");
  host.peer_disconnected("x:1");

  sign_in_as(host, "b:1", "alice-fb", 3);
  const auto forged_nonce = std::to_string(std::stoull(nonce) ^ 1ULL);
  eq(send(host, "b:1", "RECONNECT " + session + " " + forged_nonce, 4), "ERR reconnect",
     "never-issued nonce refused");
  check(host.session_clients(static_cast<std::uint32_t>(std::stoul(session))) == 1,
        "failed reconnect leaves the live endpoint attached");

  // The client dropped and came back on a new endpoint with sessionId+nonce.
  const auto rr = send(host, "b:1", "RECONNECT " + session + " " + nonce, 5);
  starts_with(rr, "OK RECONNECT " + session + " ", "reconnect issues a new ticket on the new endpoint");
  const auto w2 = words(rr);
  check(w2.size() == 8 && w2[3] == "1" && w2[4] == "1" && w2[6].size() == 32,
        "reconnect reply carries slot, version and key");
  check(w2[5] != nonce, "successful reconnect rotates the credential");
  check(host.peer_count() == 1, "only the same user's old endpoint was dropped");

  Client c;
  c.peer = "b:1";
  c.adopt_ticket(w2);
  const auto snap = c.snap(host.tick(6));
  starts_with(snap, "SNAP ", "resumed client receives the tick stream");
  eq(words(snap)[1], "2", "resume continues at the next commit");

  // Nonces are single-use; ended sessions refuse even a fresh credential.
  sign_in_as(host, "c:1", "alice-fb", 7);
  eq(send(host, "c:1", "RECONNECT " + session + " " + nonce, 7), "ERR reconnect", "reused nonce refused");
  eq(send(host, "b:1", "LEAVE", 8), "OK LEAVE", "resumed client can leave");
  sign_in_as(host, "d:1", "alice-fb", 9);
  eq(send(host, "d:1", "RECONNECT " + session + " " + w2[5], 9), "ERR reconnect",
     "ended session refuses reconnect");
}

// M33: the reply header acks the highest seq seen and sets bit i for seq
// ack-1-i. Pinned here because ack_bits_of was rewritten from 32 scans of
// the window to one pass, and nothing else checks the header bits.
void test_ack_bits() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));

  auto header_of = [&](const Bytes& frame_bytes) {
    const auto reply = host.handle_datagram(a.peer, frame_bytes.data(), frame_bytes.size(), 1);
    std::deque<std::uint32_t> scratch;
    const auto parsed = poko::net::unpack_frame(reply, a.key, scratch);
    check(parsed.ok, "ack-bits: reply frame parses");
    return parsed.header;
  };

  (void)header_of(a.frame("INPUT 1 1")); // seq 1
  (void)header_of(a.frame("INPUT 1 2")); // seq 2
  (void)header_of(a.frame("INPUT 1 3")); // seq 3
  const auto h4 = header_of(a.frame("INPUT 1 4")); // seq 4
  check(h4.ack == 4, "ack is the highest seq seen");
  check(h4.ack_bits == 0x7u, "bits 0..2 mark seqs 3, 2, 1 behind ack 4");

  a.next_seq = 6; // skip seq 5 entirely
  const auto h6 = header_of(a.frame("INPUT 1 6"));
  check(h6.ack == 6, "ack advances to 6");
  check(h6.ack_bits == 0x1Eu, "bit 0 (seq 5) clear, bits 1..4 mark seqs 4, 3, 2, 1");

  a.next_seq = 40; // everything earlier falls outside the 32-bit ack window
  const auto h40 = header_of(a.frame("INPUT 1 40"));
  check(h40.ack == 40 && h40.ack_bits == 0, "seqs more than 32 behind ack are not acked");
}

// F-06: HostServer compiles and executes a Mute rule on each tick, updating
// ServerOwned `score` in the authority snapshot; invalid rules fail closed.
void test_mute_rule_execution() {
  using poko::host::HostConfig;
  using poko::host::HostServer;
  using poko::host::kDemoSchemaText;
  HostConfig bad_cfg;
  bad_cfg.ticket_secret = "unit-test-secret";
  check(poko::authority::load_pkb_schema(kDemoSchemaText, bad_cfg.schema).code ==
            poko::authority::PkbLoadError::Code::none,
        "load demo schema");
  bad_cfg.rule_source = "fn not_tick() -> i32 { return 1; }";
  HostServer bad_host(std::move(bad_cfg));
  check(!bad_host.rule_loaded() && !bad_host.rule_error().empty(),
        "rule without tick() fails closed");

  HostConfig cfg;
  cfg.ticket_secret = "unit-test-secret";
  // OD-1 D1: the same deterministic test issuer make_host uses — this test
  // builds its config directly to layer a bad rule on top of a good one.
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  check(poko::authority::load_pkb_schema(kDemoSchemaText, cfg.schema).code ==
            poko::authority::PkbLoadError::Code::none,
        "load demo schema");
  cfg.rule_source =
      "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
      "host 133 entity_transform(handle: i32, field: i32) -> i32\n"
      "fn tick(n: i32) -> i32 {\n"
      "  if entity_at(2, 0) == 0 { return 0; }\n"
      "  if entity_transform(entity_at(2, 0), 0) > 0 { return 2; }\n"
      "  return 1;\n"
      "}\n";
  auto host_up = std::make_unique<HostServer>(std::move(cfg));
  auto& host = *host_up;
  check(host.rule_loaded(), "valid Mute rule compiles on host");
  check(host.add_slot(1, 0), "add slot 1");

  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));

  // Tick 1: cube_x=0 -> rule returns 1 -> score becomes 1.
  const auto snap1 = a.snap(host.tick(1));
  check(snap1.find("4=1") != std::string::npos, "tick 1 score updated by Mute rule");

  // Move cube_x to 5: Validated input is applied at tick 2's authority().tick(),
  // so tick 3's Mute rule reads player x=5 > 0 and adds 2 (1 + 1 + 2 = 4).
  (void)host.handle_datagram(a.peer, a.frame("INPUT 1 5").data(), a.frame("INPUT 1 5").size(), 2);
  (void)a.snap(host.tick(2));
  const auto snap3 = a.snap(host.tick(3));
  check(snap3.find("4=4") != std::string::npos, "tick 3 score reflects player position via world hostcall");
}

// D5 (OD-3): HostRuleRunner passes the emitter's per-function allow: ceilings
// through to the VM and caps the operator grant (replicate|spawn, no ui) by
// the module's allow: ceiling. A rule whose ceiling lacks a bit the hostcall
// needs traps capability_denied at the first privileged hostcall; granted-bit
// rules and rules without any allow: run unchanged.
void test_mute_rule_capability_ceiling() {
  using poko::host::HostRuleRunner;
  using poko::mute::WorldHostContext;

  check(poko::host::HostRuleRunner::kHostGrant ==
            (poko::mute::capability_replicate | poko::mute::capability_spawn),
        "host grant is replicate|spawn (inert ui bit dropped)");

  const auto pos_x = [](std::int32_t x) {
    return poko::math::FixedVec3{poko::math::Fixed::from_raw(x),
                                 poko::math::Fixed::zero(), poko::math::Fixed::zero()};
  };
  auto seeded_world = [&pos_x] {
    WorldHostContext world;
    (void)poko::mute::world_spawn(world, 2u, pos_x(32768), poko::math::Fixed::zero());
    return world;
  };
  const std::string denied = "mute vm trap code " +
      std::to_string(static_cast<int>(poko::mute::VmErrorCode::capability_denied));

  // A rule declaring only granted bits runs unchanged.
  {
    HostRuleRunner runner;
    check(runner.load(
              "allow: Replicate\n"
              "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
              "fn tick(n: i32) -> i32 { return entity_at(2, 0); }\n"),
          "granted-bit rule compiles");
    WorldHostContext world = seeded_world();
    std::string err;
    const std::int32_t r = runner.step(world, 1, &err);
    check(err.empty(), "granted-bit rule runs without trap");
    check(r != 0, "granted-bit rule reads the spawned entity");
  }

  // A rule whose allow: ceiling exceeds the operator grant compiles (the
  // ceiling is static) but traps capability_denied at the first hostcall.
  {
    HostRuleRunner runner;
    check(runner.load(
              "allow: Net\n"
              "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
              "fn tick(n: i32) -> i32 { return entity_at(2, 0); }\n"),
          "over-grant ceiling rule compiles");
    WorldHostContext world = seeded_world();
    std::string err;
    const std::int32_t r = runner.step(world, 1, &err);
    check(r == 0 && err == denied,
          "ceiling without Replicate traps capability_denied at first hostcall");
  }

  // allow: with only unknown names is a zero ceiling: every hostcall denied.
  {
    HostRuleRunner runner;
    check(runner.load(
              "allow: Teleport\n"
              "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
              "fn tick(n: i32) -> i32 { return entity_at(2, 0); }\n"),
          "unknown-name ceiling rule compiles");
    WorldHostContext world = seeded_world();
    std::string err;
    const std::int32_t r = runner.step(world, 1, &err);
    check(r == 0 && err == denied,
          "unknown-only ceiling denies every hostcall (fail closed)");
  }

  // No allow: declaration: the operator grant is the ceiling (existing rules
  // keep running).
  {
    HostRuleRunner runner;
    check(runner.load(
              "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
              "fn tick(n: i32) -> i32 { return entity_at(2, 0); }\n"),
          "un-annotated rule compiles");
    WorldHostContext world = seeded_world();
    std::string err;
    const std::int32_t r = runner.step(world, 1, &err);
    check(err.empty() && r != 0, "un-annotated rule runs under the operator grant");
  }
}

// P3 D1: chat is SIGNIN-gated exactly like JOIN.
void test_chat_requires_signin() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  eq(send(host, "a:1", "CHAT hi", 0), "ERR chat not-signed-in", "chat before sign-in refused");
  // Signed in but the message is empty after sanitize.
  eq(sign_in_as(host, "a:1", "alice-fb", 0), "OK SIGNIN u-000000000001", "sign-in for chat");
  eq(send(host, "a:1", "CHAT    ", 0), "ERR chat empty", "whitespace-only message refused");
  eq(send(host, "a:1", "CHAT", 0), "ERR chat empty", "bare CHAT refused");
  // A spoofed-author form is impossible on the wire: the host attributes.
  eq(send(host, "a:1", "CHAT hello there", 0), "OK CHAT", "chat accepted");
}

// P3 D1: relay is lobby-wide, attributed, and drained on the tick.
void test_chat_relay_fanout() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  sign_in_as(host, "b:1", "bob-fb", 0);
  sign_in_as(host, "c:1", "carol-fb", 0);
  eq(send(host, "a:1", "WATCH", 0), "OK WATCH", "alice watches");
  eq(send(host, "b:1", "WATCH", 0), "OK WATCH", "bob watches");
  // carol does not WATCH: she gets nothing.
  eq(send(host, "a:1", "CHAT hello world", 1), "OK CHAT", "chat accepted");
  const auto out = host.tick(2);
  const auto la = fanout_lines(out, "a:1");
  const auto lb = fanout_lines(out, "b:1");
  const auto lc = fanout_lines(out, "c:1");
  check(la.size() >= 1 && lb.size() >= 1, "both watchers received fan-out");
  bool alice_got = false, bob_got = false;
  for (const auto& l : la) alice_got = alice_got || l == "CHAT u-000000000001 hello world";
  for (const auto& l : lb) bob_got = bob_got || l == "CHAT u-000000000001 hello world";
  check(alice_got, "alice sees the attributed chat");
  check(bob_got, "bob sees the attributed chat");
  check(lc.empty(), "non-watching peer receives nothing");
  // The sender's own relay carries the host-assigned uid, not a client claim.
  check(std::string("CHAT u-000000000001 hello world").find("alice-fb") == std::string::npos,
        "relay carries the uid, never the raw claim");
}

// P3 D1: the rest-of-line bound is 256 sanitized chars; 257 is refused.
void test_chat_rejects_oversize() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  eq(send(host, "a:1", "WATCH", 0), "OK WATCH", "watch for oversize test");
  const std::string ok_msg(256, 'x');
  eq(send(host, "a:1", "CHAT " + ok_msg, 0), "OK CHAT", "256 chars accepted");
  (void)host.tick(1); // drain the queue so the next message is not rate-limited
  const std::string long_msg(257, 'y');
  eq(send(host, "a:1", "CHAT " + long_msg, 1), "ERR chat too-long", "257 chars refused");
  // Control characters are stripped before the bound is checked. The
  // literal is split so \x01 cannot swallow the following 'b' as a hex digit.
  const std::string with_ctl = std::string("a\x01" "b\x02" "c");
  eq(send(host, "a:1", "CHAT " + with_ctl, 1), "OK CHAT", "control chars stripped, not refused");
  const auto out = host.tick(2); // drains the sanitized message
  bool stripped_ok = false;
  for (const auto& l : fanout_lines(out, "a:1"))
    stripped_ok = stripped_ok || l == "CHAT u-000000000001 abc";
  check(stripped_ok, "relayed message is the sanitized text");
}

// P3 D1: at most one queued message per peer per tick.
void test_chat_rate_one_per_tick() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  eq(send(host, "a:1", "WATCH", 0), "OK WATCH", "watch for rate test");
  eq(send(host, "a:1", "CHAT first", 1), "OK CHAT", "first message queued");
  eq(send(host, "a:1", "CHAT second", 1), "ERR chat rate-limited", "second message same tick refused");
  const auto out = host.tick(2);
  std::size_t chats = 0;
  for (const auto& l : fanout_lines(out, "a:1"))
    if (l == "CHAT u-000000000001 first") ++chats;
  check(chats == 1, "exactly one chat relayed");
  // The next tick accepts again.
  eq(send(host, "a:1", "CHAT third", 2), "OK CHAT", "queue drained: next tick accepts");
}

// P3 D1: every transition emits PRESENCE to watchers.
void test_presence_transitions_emit_events() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  // Alice signs in first so her uid is u-000000000001; the watcher (u-2)
  // subscribes to observe her transitions.
  sign_in_as(host, "a:1", "alice-fb", 0);
  sign_in_as(host, "w:1", "watcher-fb", 0);
  eq(send(host, "w:1", "WATCH", 0), "OK WATCH", "watcher watches");
  // Drain: sign-in -> online.
  auto out = host.tick(1);
  bool online = false;
  for (const auto& l : fanout_lines(out, "w:1"))
    online = online || l == "PRESENCE u-000000000001 online";
  check(online, "sign-in emits PRESENCE online");

  // JOIN attach -> in-game (with game id).
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "OK JOIN 1 ", "joined");
  out = host.tick(2);
  bool in_game = false;
  for (const auto& l : fanout_lines(out, "w:1"))
    in_game = in_game || l == "PRESENCE u-000000000001 in-game poko-demo";
  check(in_game, "attach emits PRESENCE in-game with game id");

  // LEAVE -> online again.
  eq(send(host, "a:1", "LEAVE", 3), "OK LEAVE", "left");
  out = host.tick(4);
  bool back_online = false;
  for (const auto& l : fanout_lines(out, "w:1"))
    back_online = back_online || l == "PRESENCE u-000000000001 online";
  check(back_online, "seat release emits PRESENCE online");

  // Peer erased (no seat held) -> offline.
  host.peer_disconnected("a:1");
  out = host.tick(5);
  bool offline = false;
  for (const auto& l : fanout_lines(out, "w:1"))
    offline = offline || l == "PRESENCE u-000000000001 offline";
  check(offline, "peer erase emits PRESENCE offline");
}

// P3 D1: transitions and the 20 s refresh reach the injected pusher.
void test_presence_push_on_transitions() {
  FakePusher pusher;
  auto host_up = make_host(1);
  auto& host = *host_up;
  host.set_presence_pusher(&pusher);

  sign_in_as(host, "a:1", "alice-fb", 0);
  (void)host.tick(1);
  check(pusher.saw("u-000000000001", "online"), "sign-in pushed online");

  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "OK JOIN 1 ", "joined");
  (void)host.tick(2);
  check(pusher.saw("u-000000000001", "in-game"), "attach pushed in-game");

  // No transition: no new pushes until the 20 s refresh.
  pusher.clear();
  (void)host.tick(3);
  check(pusher.events.empty(), "no transition: no push");
  (void)host.tick(21); // 20 s after the last refresh epoch
  check(pusher.for_user("u-000000000001") == 1, "20 s refresh pushes the current state once");

  eq(send(host, "a:1", "LEAVE", 22), "OK LEAVE", "left");
  (void)host.tick(23);
  check(pusher.saw("u-000000000001", "online"), "seat release pushed online");
}

// P3 D1: a dropped socket with a held seat must NOT flip presence offline.
void test_seat_held_not_offline() {
  FakePusher pusher;
  auto host_up = make_host(1);
  auto& host = *host_up;
  host.set_presence_pusher(&pusher);

  sign_in_as(host, "a:1", "alice-fb", 0);
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "OK JOIN 1 ", "joined");
  (void)host.tick(2);
  check(pusher.saw("u-000000000001", "in-game"), "in-game before the drop");

  pusher.clear();
  host.peer_disconnected("a:1"); // socket dies, seat stays
  (void)host.tick(3);
  check(!pusher.saw("u-000000000001", "offline"), "held seat: no offline push");
  check(host.presence_of("u-000000000001") != nullptr &&
            host.presence_of("u-000000000001")->state == "in-game",
        "presence stays in-game while the seat is held");

  // The reconnect window expires: the seat is pruned and the user (whose
  // peer record is gone) goes offline. The disconnect landed at tick 3, so
  // the ~30 s window ends around tick 34.
  (void)host.tick(40);
  (void)host.tick(41);
  check(pusher.saw("u-000000000001", "offline"), "pruned seat pushes offline");
  check(host.presence_of("u-000000000001") == nullptr, "offline erases the entry");
}

// P6 D1: the observability snapshot — histogram, CCU, join/leave and error
// counters — driven with synthetic sessions and deterministic time.
void test_stats_snapshot() {
  auto host_up = make_host(2);
  auto& host = *host_up;

  // Fresh: nothing counted, and the render is one structured line.
  const auto fresh = host.stats_snapshot();
  check(fresh.ticks == 0 && fresh.joins == 0 && fresh.leaves == 0, "a fresh host counts nothing");
  check(fresh.render_to_text().rfind("stats ", 0) == 0, "render_to_text starts with 'stats '");
  check(fresh.render_to_text().find('\n') == std::string::npos, "render_to_text is a single line");

  sign_in_as(host, "a:1", "alice-fb", 0);
  sign_in_as(host, "b:1", "bob-fb", 0);
  starts_with(send(host, "a:1", "JOIN req-a", 1), "OK JOIN ", "alice joined for the stats run");
  starts_with(send(host, "b:1", "JOIN req-b", 1), "OK JOIN ", "bob joined for the stats run");

  const auto joined = host.stats_snapshot();
  check(joined.joins == 2, "two seated endpoints count two joins");
  check(joined.slot_ccu[1] == 2, "the registry's per-slot CCU shows both seats");
  check(joined.slot_ccu[2] == 0, "the idle slot counts zero CCU");
  check(joined.sessions == 1 && joined.peers == 2, "live session and peer counts");
  check(joined.render_to_text().find("joins=2") != std::string::npos, "render_to_text carries joins=2");
  check(joined.render_to_text().find("ccu=1:2") != std::string::npos, "render_to_text carries the per-slot CCU");

  // One of each error class: structurally broken, unauthenticated frame,
  // refused sign-in, refused verb.
  (void)host.handle_datagram("c:1", nullptr, 0, 1);
  const Bytes junk{0x15, 0, 1, 2, 3};
  (void)host.handle_datagram("c:1", junk.data(), junk.size(), 1);
  eq(send(host, "c:2", "SIGNIN not-a-token", 1), "ERR sign-in", "garbage token refused");
  eq(send(host, "a:1", "BOGUS", 1), "ERR unknown-command", "unknown verb refused");
  const auto errored = host.stats_snapshot();
  check(errored.errors[static_cast<std::size_t>(poko::host::HostErrKind::malformed)] == 1, "malformed counted");
  check(errored.errors[static_cast<std::size_t>(poko::host::HostErrKind::unauthenticated)] == 1,
        "unauthenticated counted");
  check(errored.errors[static_cast<std::size_t>(poko::host::HostErrKind::sign_in)] == 1, "sign-in refusal counted");
  check(errored.errors[static_cast<std::size_t>(poko::host::HostErrKind::rejected)] == 1, "rejected counted");
  check(errored.render_to_text().find("err_malformed=1") != std::string::npos,
        "render_to_text carries the error counters");

  // Every completed tick lands in exactly one histogram bucket.
  for (std::uint64_t t = 2; t <= 6; ++t) (void)host.tick(t);
  const auto ticked = host.stats_snapshot();
  check(ticked.ticks == 5, "five synthetic ticks counted");
  std::uint64_t hist_total = 0;
  for (const auto bucket : ticked.tick_ms_hist) hist_total += bucket;
  check(hist_total == 5, "the tick histogram buckets move with the ticks");

  eq(send(host, "a:1", "LEAVE", 6), "OK LEAVE", "leave accepted for the stats run");
  check(host.stats_snapshot().leaves == 1, "one LEAVE counts one departure");

  // Empty lists render as '-' so the line shape is stable when idle.
  const auto idle = poko::host::HostStats{}.render_to_text();
  check(idle.find("tick_ms_hist=-") != std::string::npos, "an empty histogram renders as '-'");
  check(idle.find("ccu=-") != std::string::npos, "empty CCU renders as '-'");

  // OD-6 D3: the retained replay-guard size rides the snapshot and the line.
  // The fresh host has burned no nonces; the render carries the field either
  // way so the soak driver can watch it plateau.
  check(fresh.used_nonces == 0, "a fresh host retains no used nonces");
  check(fresh.render_to_text().find("used_nonces=0") != std::string::npos,
        "render_to_text carries the used_nonces field");
  // The allocator totals are present in the line shape (glibc reports real
  // values; other platforms report zeros — the field is always rendered).
  check(fresh.render_to_text().find("mem_in_use=") != std::string::npos,
        "render_to_text carries the mem_in_use field");
  check(fresh.render_to_text().find("mem_arena=") != std::string::npos,
        "render_to_text carries the mem_arena field");

  // The count moves with real churn, not just the fresh-host zero: refused
  // reconnects retain nothing, a successful one burns exactly one entry.
  {
    sign_in_as(host, "n:1", "nonce-fb", 0);
    const auto w = words(send(host, "n:1", "JOIN req-n", 1));
    host.peer_disconnected("n:1");
    // A different signed-in user has no seat in the session: refused before
    // the nonce is even examined, nothing retained.
    sign_in_as(host, "m:1", "mallory-fb", 1);
    eq(send(host, "m:1", "RECONNECT " + w[2] + " " + w[5], 2), "ERR reconnect",
       "another user cannot present the credential");
    check(host.stats_snapshot().used_nonces == 0,
          "a refused reconnect retains nothing");
    // The seat holder presenting a never-issued value: refused as invalid,
    // and invalid attacker-chosen values are never retained.
    const auto forged = std::to_string(std::stoull(w[5]) ^ 1ULL);
    eq(send(host, "m:1", "RECONNECT " + w[2] + " " + forged, 3), "ERR reconnect",
       "never-issued nonce refused");
    check(host.stats_snapshot().used_nonces == 0,
          "an invalid nonce is never retained");
    // The real holder presents the real credential: one burn, count 1.
    sign_in_as(host, "n:2", "nonce-fb", 4);
    starts_with(send(host, "n:2", "RECONNECT " + w[2] + " " + w[5], 5), "OK RECONNECT ",
                "the holder's reconnect succeeds");
    check(host.stats_snapshot().used_nonces == 1,
          "one successful reconnect burns exactly one retained nonce");
    // The burned credential is single-use: the replay refuses and retains
    // nothing new.
    eq(send(host, "n:2", "RECONNECT " + w[2] + " " + w[5], 6), "ERR reconnect",
       "the burned nonce replays as refused");
    check(host.stats_snapshot().used_nonces == 1,
          "a replayed nonce adds no second entry");
  }
}

// OD-1 D1 acceptance: every unverified credential is refused with a generic
// ERR, and a refusal leaves nothing behind — no peer record, no presence
// transition, and no account row (proven by the first *accepted* sign-in
// still minting u-1, which a refused row would have stolen).
void test_sign_in_rejects_unverified_tokens() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  const std::size_t peers_before = host.peer_count();
  using namespace poko::test_tokens;

  eq(send(host, "g:1", "SIGNIN not-a-jwt", 0), "ERR sign-in", "garbage token refused");
  eq(send(host, "g:1", "SIGNIN " + make_forged_token("mallory-fb"), 0), "ERR sign-in",
     "forged signature refused");
  eq(send(host, "g:1",
          "SIGNIN " + make_token("expired-fb", kTestProject, kTestNow - 60, kTestNow - 1), 0),
     "ERR sign-in", "expired token refused");
  eq(send(host, "g:1", "SIGNIN " + make_token("cross-fb", "other-game"), 0), "ERR sign-in",
     "wrong-project token refused");
  eq(send(host, "g:1",
          "SIGNIN " + make_token("nokid-fb", kTestProject, kTestNow - 60, kTestNow + 3600, ""), 0),
     "ERR sign-in", "empty-kid header refused");
  const std::string huge_token(poko::net::kMaxDatagramBytes, 'e'); // "SIGNIN " + this exceeds the wire cap
  eq(send(host, "g:1", "SIGNIN " + huge_token, 0), "", "an over-long credential is silenced at the wire cap");

  check(host.peer_count() == peers_before, "no refused sign-in creates a peer record");
  check(host.presence_of("mallory-fb") == nullptr && host.presence_of("cross-fb") == nullptr &&
            host.presence_of("expired-fb") == nullptr,
        "no refused sign-in emits a presence transition");

  // The proof that nothing was minted: the first accepted sign-in still gets
  // u-000000000001, which any refusal-created row would have consumed.
  // (OD-2 D2: the refusals above also tripped the per-peer failure cap, so
  // the honest sign-in comes from a fresh peer_key — exactly what a real
  // client's reconnect does; the IP level is far from tripped at 5 < 30.)
  eq(sign_in_as(host, "g:2", "alice-fb"), "OK SIGNIN u-000000000001",
     "the accepted sign-in after the refusals still mints u-1");
  check(host.presence_of("u-000000000001") != nullptr, "accepted sign-in emits its presence transition");

  // An unconfigured host (no Firebase project / verifier / clock) fails
  // every sign-in closed — there is no dev-mode fallback to fall back to.
  poko::host::HostConfig raw_cfg;
  raw_cfg.tick_hz = 1;
  raw_cfg.ticket_secret = "demo-secret";
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, raw_cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "unconfigured: demo schema parses");
  poko::host::HostServer unconfigured(std::move(raw_cfg));
  eq(send(unconfigured, "g:1", "SIGNIN " + make_token("anyone-fb"), 0), "ERR sign-in",
     "unconfigured host fails closed on SIGNIN");
  eq(send(unconfigured, "g:1", "SIGNIN anyone-fb", 0), "ERR sign-in",
     "unconfigured host refuses even a fake-uid SIGNIN");
  check(unconfigured.peer_count() == 0, "unconfigured host creates no peer records");
}

// OD-2 D2 acceptance: the SIGNIN failure cap. Every knob is read from the
// config fields (never hard-coded twice); time is a mutable wall clock
// swapped into HostConfig, so cooldowns are deterministic with no sleeps.
void test_sign_in_failure_cap() {
  namespace tt = poko::test_tokens;

  // A cap-specific host: mutable unix clock, deliberately tiny knobs.
  std::int64_t clock = tt::kTestNow;
  poko::host::HostConfig cfg;
  cfg.tick_hz = 1;
  cfg.ticket_secret = "demo-secret";
  cfg.firebase_project_id = tt::kTestProject;
  cfg.rsa_verify = tt::hmac_rsa_verify;
  cfg.unix_now = [&clock] { return clock; };
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "cap: demo schema parses");
  cfg.sign_in_max_failures = 5;
  cfg.sign_in_window_sec = 300;
  cfg.sign_in_cooldown_sec = 900;
  cfg.sign_in_ip_max_failures = 30;
  poko::host::HostServer host(std::move(cfg));

  // Defaults stay fail-closed on an unconfigured host: a default-constructed
  // HostConfig already carries the approved nonzero knobs (5/300/900/30).
  {
    poko::host::HostConfig defaults;
    check(defaults.sign_in_max_failures == 5 && defaults.sign_in_window_sec == 300 &&
              defaults.sign_in_cooldown_sec == 900 && defaults.sign_in_ip_max_failures == 30,
          "cap: defaults are the approved nonzero values (unset never means disabled)");
  }

  // Five failures trip the cap; the 6th attempt — even with a VALID token —
  // is refused with the same generic ERR (D2-c: no distinct rate-limit reply,
  // never a hint that the cap exists or when it resets).
  const std::string locked_reply = send(host, "cap:1", "SIGNIN garbage", 0);
  eq(locked_reply, "ERR sign-in", "cap: failure 1 is the generic ERR");
  for (int i = 1; i < 5; ++i) eq(send(host, "cap:1", "SIGNIN garbage", 0), "ERR sign-in", "cap: failure refused");
  eq(send(host, "cap:1", "SIGNIN " + tt::make_token("honest-fb"), 0), "ERR sign-in",
     "cap: the 6th attempt is refused even with a valid token");
  check(host.peer_count() == 0, "cap: a lockout creates no peer record");

  // A fresh peer_key from the same IP is NOT poisoned by a neighbor's
  // failures (per-key lockout is per-key), and the neighbor recovers after
  // the cooldown — one second before the deadline counts as locked.
  eq(send(host, "cap:2", "SIGNIN " + tt::make_token("honest-fb"), 0), "OK SIGNIN u-000000000001",
     "cap: a fresh peer_key is not poisoned by a neighbor's lockout");
  clock += 899;
  eq(send(host, "cap:1", "SIGNIN " + tt::make_token("honest-fb"), 0), "ERR sign-in",
     "cap: one second before the deadline is still locked");
  clock += 1;
  eq(send(host, "cap:1", "SIGNIN " + tt::make_token("other-fb"), 0), "OK SIGNIN u-000000000002",
     "cap: after the cooldown the peer recovers");

  // A successful SIGNIN resets the count mid-window: 4 failures, a success,
  // then 4 more failures stay under the cap.
  for (int i = 0; i < 4; ++i) eq(send(host, "cap:3", "SIGNIN garbage", 0), "ERR sign-in", "cap: pre-reset failures");
  eq(sign_in_as(host, "cap:3", "reset-fb"), "OK SIGNIN u-000000000003", "cap: sign-in succeeds mid-window");
  for (int i = 0; i < 4; ++i) eq(send(host, "cap:3", "SIGNIN garbage", 0), "ERR sign-in", "cap: post-reset failures");
  eq(sign_in_as(host, "cap:3", "reset-fb"), "OK SIGNIN u-000000000003",
     "cap: reset-on-success keeps a 4-failure dribble under the cap");
}

// D2-b: the per-IP ceiling. Failures across rotating peer_keys on one IP
// aggregate; a success from that IP resets the bucket; "off" (0) disables
// the level entirely.
void test_sign_in_ip_cap() {
  namespace tt = poko::test_tokens;
  std::int64_t clock = tt::kTestNow;
  auto make = [&](std::uint32_t ip_cap) {
    poko::host::HostConfig cfg;
    cfg.tick_hz = 1;
    cfg.ticket_secret = "demo-secret";
    cfg.firebase_project_id = tt::kTestProject;
    cfg.rsa_verify = tt::hmac_rsa_verify;
    cfg.unix_now = [&clock] { return clock; };
    const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
    check(err.code == poko::authority::PkbLoadError::Code::none, "ip cap: demo schema parses");
    cfg.sign_in_max_failures = 500; // keep the per-key level out of the way
    cfg.sign_in_window_sec = 300;
    cfg.sign_in_cooldown_sec = 900;
    cfg.sign_in_ip_max_failures = ip_cap;
    return std::make_unique<poko::host::HostServer>(std::move(cfg));
  };

  // Rotating peer_keys (the UDP port-rotation attack) on one /32: the 30th
  // failure locks the ADDRESS, and a valid token from a 31st fresh key on
  // that IP is refused even though its own per-key count is 1.
  auto host_up = make(30);
  auto& host = *host_up;
  for (int i = 1; i <= 30; ++i)
    eq(send(host, "10.0.0.1:" + std::to_string(4000 + i), "SIGNIN garbage", 0), "ERR sign-in",
       "ip cap: rotating-key failure refused");
  eq(send(host, "10.0.0.1:9999", "SIGNIN " + tt::make_token("honest-fb"), 0), "ERR sign-in",
     "ip cap: a valid token on the tripped address is refused");
  // A different address is untouched.
  eq(sign_in_as(host, "10.0.0.2:4000", "alice-fb"), "OK SIGNIN u-000000000001",
     "ip cap: another address is unaffected by the lockout");

  // A success from the tripped address resets its IP bucket... via a fresh
  // key after the cooldown lifts.
  clock += 900;
  eq(sign_in_as(host, "10.0.0.1:9999", "bob-fb"), "OK SIGNIN u-000000000002",
     "ip cap: after the cooldown a success from the address clears it");
  for (int i = 1; i <= 29; ++i)
    eq(send(host, "10.0.0.1:" + std::to_string(6000 + i), "SIGNIN garbage", 0), "ERR sign-in",
       "ip cap: post-reset failures refused");
  eq(sign_in_as(host, "10.0.0.1:9999", "bob-fb"), "OK SIGNIN u-000000000002",
     "ip cap: 29 post-reset failures + a success stay under the 30 ceiling");

  // --sign-in-ip-cap=off (0): rotating-key failures never lock the address.
  auto off_up = make(0);
  auto& off = *off_up;
  for (int i = 1; i <= 60; ++i)
    eq(send(off, "10.0.0.1:" + std::to_string(7000 + i), "SIGNIN garbage", 0), "ERR sign-in",
       "ip cap off: rotating-key failure refused (per-key only)");
  eq(sign_in_as(off, "10.0.0.1:7999", "carol-fb"), "OK SIGNIN u-000000000001",
     "ip cap off: the address never locks");
}

// D2 invariants: a lockout touches only the reply — a signed-in, seat-holding
// peer keeps its Peer record, its seat, and its JOIN/RECONNECT paths — and
// the failure maps prune expired rows so memory stays bounded across many
// peer_keys.
void test_sign_in_cap_invariants() {
  namespace tt = poko::test_tokens;
  std::int64_t clock = tt::kTestNow;
  poko::host::HostConfig cfg;
  cfg.tick_hz = 1;
  cfg.ticket_secret = "demo-secret";
  cfg.firebase_project_id = tt::kTestProject;
  cfg.rsa_verify = tt::hmac_rsa_verify;
  cfg.unix_now = [&clock] { return clock; };
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "invariants: demo schema parses");
  cfg.sign_in_max_failures = 5;
  cfg.sign_in_window_sec = 300;
  cfg.sign_in_cooldown_sec = 900;
  cfg.sign_in_ip_max_failures = 30;
  poko::host::HostServer host(std::move(cfg));
  check(host.add_slot(1, 0), "invariants: slot registered");

  // Alice signs in and joins (holding a seat), then her endpoint accumulates
  // a lockout. The lockout refuses further SIGNINs from that key but must
  // never erase the Peer: the seat survives and RECONNECT still works.
  sign_in_as(host, "inv:1", "alice-fb", 0);
  const auto w = words(send(host, "inv:1", "JOIN req-a-1", 1));
  eq(std::string(w[0]), "OK", "invariants: joined before the lockout");
  const std::string session = w[2];
  const std::string nonce = w[5];
  for (int i = 0; i < 5; ++i) eq(send(host, "inv:1", "SIGNIN garbage", 0), "ERR sign-in", "invariants: trip the cap");
  eq(send(host, "inv:1", "SIGNIN " + tt::make_token("alice-fb"), 0), "ERR sign-in",
     "invariants: the capped peer's SIGNIN is refused");
  check(host.peer_count() == 1, "invariants: the lockout did not erase the Peer record");
  check(host.session_clients(static_cast<std::uint32_t>(std::stoul(session))) == 1,
        "invariants: the seat stays attached through the lockout");
  // Reconnect from a fresh key with the held nonce: the exact honest-retry
  // path (socket death -> fresh key -> SIGNIN -> RECONNECT).
  sign_in_as(host, "inv:2", "alice-fb", 2);
  starts_with(send(host, "inv:2", "RECONNECT " + session + " " + nonce, 3), "OK RECONNECT ",
              "invariants: RECONNECT still works from a fresh key after a neighbor lockout");
  check(host.peer_count() == 1, "invariants: reconnect evicted exactly the stale endpoint");

  // Pruning: many UDP-shaped peer_keys (never disconnected) hammer SIGNIN
  // once each; once their windows expire the buckets are shed, so the maps
  // do not grow with the number of keys ever seen.
  clock += 1000;
  for (int i = 0; i < 50; ++i) (void)send(host, "10.9.0." + std::to_string(i) + ":1", "SIGNIN garbage", 0);
  check(host.sign_in_failure_buckets() > 0, "invariants: live failure buckets exist after failures");
  clock += 300 + 900; // past window and cooldown: every row is dead
  (void)send(host, "10.9.0.0:1", "SIGNIN " + tt::make_token("alice-fb"), 0); // a lookup triggers the sweep
  check(host.sign_in_failure_buckets() <= 2,
        "invariants: expired buckets are pruned on lookup (memory stays bounded)");
}

void test_launch_ticket_gate() {
  namespace tt = poko::test_tokens;
  // P6 D3 (P0-6): with require_launch_ticket, only a control-plane-issued
  // ticket seats a session; absent, forged, tampered, wrong-game and
  // expired tickets all refuse.
  std::int64_t clock = tt::kTestNow;
  poko::host::HostConfig launch_cfg;
  launch_cfg.tick_hz = 1;
  launch_cfg.ticket_secret = "demo-secret";
  launch_cfg.platform_slots = 1;
  launch_cfg.firebase_project_id = "test-project";
  launch_cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  launch_cfg.unix_now = [&clock] { return clock; };
  launch_cfg.require_launch_ticket = true;
  const auto launch_schema_err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, launch_cfg.schema);
  check(launch_schema_err.code == poko::authority::PkbLoadError::Code::none, "launch: demo schema parses");
  poko::host::HostServer launch_host(std::move(launch_cfg));
  check(launch_host.add_slot(1, 0), "launch: slot registered");
  eq(sign_in_as(launch_host, "l:1", "alice-fb", 0), "OK SIGNIN u-000000000001", "launch: signed in");

  // No ticket yet: JOIN never seats.
  eq(send(launch_host, "l:1", "JOIN req-l-1", 1), "ERR launch-ticket", "launch: no ticket, no seat");

  // The control plane's ticket builder: the matchmake route's canonical
  // text and truncated HMAC (signLaunchTicket's exact output).
  const auto ticket_line = [&](const char* session, const char* mac_hex, std::uint64_t issued) {
    // LAUNCH <session_id> <slot_id> <game_id> <word_key> <issued_at> <expires_at> <mac_hex>
    return "LAUNCH " + std::string(session) + " slot_reg_1 poko-demo word-1 " +
           std::to_string(issued) + " " + std::to_string(issued + 30) + " " + mac_hex;
  };
  const auto ticket_mac_hex = [&](const char* session, std::uint64_t issued) {
    const std::string text = std::string("poko-launch 1\n") + session + "\nslot_reg_1\npoko-demo\nword-1\n" +
                             std::to_string(issued) + "\n" + std::to_string(issued + 30) + "\n";
    const auto mac = poko::net::hmac_sha256(std::vector<std::uint8_t>("demo-secret", "demo-secret" + 11),
                                            reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    std::string hex;
    static const char* kHex = "0123456789abcdef";
    for (std::size_t i = 0; i < 8; ++i) {
      hex.push_back(kHex[mac[i] >> 4]);
      hex.push_back(kHex[mac[i] & 0x0f]);
    }
    return hex;
  };

  // A forged MAC (same fields, wrong key) is refused and never seats.
  eq(send(launch_host, "l:1", ticket_line("sess_forge", "0123456789abcdef", 1'700'000'000), 1),
     "ERR launch-ticket", "launch: forged MAC refused");
  eq(send(launch_host, "l:1", "JOIN req-l-2", 1), "ERR launch-ticket", "launch: a refused ticket never seats");

  // A tampered MAC (one flipped hex nibble off the real one) is refused.
  const std::string real_mac = ticket_mac_hex("sess_tamper", 1'700'000'000);
  std::string flipped(real_mac);
  flipped[0] = flipped[0] == '0' ? '1' : '0';
  eq(send(launch_host, "l:1", ticket_line("sess_tamper", flipped.c_str(), 1'700'000'000), 1),
     "ERR launch-ticket", "launch: tampered MAC refused");

  // An expired ticket (issued 31 s ago) is refused.
  eq(send(launch_host, "l:1", ticket_line("sess_late", ticket_mac_hex("sess_late", 1'700'000'000 - 31).c_str(), 1'700'000'000 - 31), 1),
     "ERR launch-ticket-expired", "launch: expired ticket refused");

  // A valid control-plane ticket seats: OK LAUNCH, then the JOIN goes through.
  eq(send(launch_host, "l:1", ticket_line("sess_ok", ticket_mac_hex("sess_ok", 1'700'000'000).c_str(), 1'700'000'000), 1),
     "OK LAUNCH", "launch: valid ticket accepted");
  starts_with(send(launch_host, "l:1", "JOIN req-l-3", 1), "OK JOIN ", "launch: a verified ticket seats");

  // A ticket for another game is refused even with a valid MAC.
  const auto wrong_game_mac = [&](const char* session, const char* game, std::uint64_t issued) {
    const std::string text = std::string("poko-launch 1\n") + session + "\nslot_reg_1\n" + game +
                             "\nword-1\n" + std::to_string(issued) + "\n" + std::to_string(issued + 30) + "\n";
    const auto mac = poko::net::hmac_sha256(std::vector<std::uint8_t>("demo-secret", "demo-secret" + 11),
                                            reinterpret_cast<const std::uint8_t*>(text.data()), text.size());
    std::string hex;
    static const char* kHex = "0123456789abcdef";
    for (std::size_t i = 0; i < 8; ++i) {
      hex.push_back(kHex[mac[i] >> 4]);
      hex.push_back(kHex[mac[i] & 0x0f]);
    }
    return hex;
  };
  eq(send(launch_host, "l:1",
          ticket_line("sess_other", wrong_game_mac("sess_other", "other-game", 1'700'000'000).c_str(), 1'700'000'000), 1),
     "ERR launch-ticket", "launch: a ticket for another game never seats");

  // Standalone posture unchanged: without the flag LAUNCH is refused and
  // JOIN seats as before.
  auto standalone = make_host(1);
  eq(send(*standalone, "s:1", "LAUNCH sess_x slot_1 poko-demo word-1 0 30 0123456789abcdef", 0),
     "ERR launch-not-required", "launch: standalone host takes no tickets");
  eq(sign_in_as(*standalone, "s:1", "alice-fb", 0), "OK SIGNIN u-000000000001", "launch: standalone signs in");
  starts_with(send(*standalone, "s:1", "JOIN req-s-1", 1), "OK JOIN ",
              "launch: standalone seats without any ticket");
}

// S1: movement plausibility ships in the demo schema text, so the default
// host (no --schema, no --rules) refuses teleports, speed hacks and arena
// escapes without any operator flag.
void test_default_movement_rules() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));

  eq(a.send_frame(host, a.frame("INPUT 5 10"), 1), "ACK accepted 5",
     "S1: a plausible p1_x step is accepted by default");
  eq(a.send_frame(host, a.frame("INPUT 5 41"), 1), "ACK discarded 5",
     "S1: velocity_cap rejects a 41 cm jump from committed 0");
  eq(a.send_frame(host, a.frame("INPUT 5 900"), 1), "ACK discarded 5",
     "S1: bounds rejects a teleport outside the 8 m arena");

  const auto snap = a.snap(host.tick(2));
  eq(words(snap)[8], "5=10", "S1: only the plausible step committed");
  check(a.send_frame(host, a.frame("INPUT 5 50"), 2).find("accepted") != std::string::npos,
        "S1: +40 cm from the committed 10 is within the per-tick budget");
  (void)a.snap(host.tick(3));
  eq(a.send_frame(host, a.frame("INPUT 5 91"), 3), "ACK discarded 5",
     "S1: +41 cm over budget is rejected against the committed value");
  // Yaw is Validated (not Trusted) and capped: a 90 deg turn in one tick
  // passes, a 180 deg/tick jump does not.
  eq(a.send_frame(host, a.frame("INPUT 7 -90"), 3), "ACK accepted 7",
     "S1: yaw is validated and a 90 deg turn is within the cap");
  (void)a.snap(host.tick(4));
  eq(a.send_frame(host, a.frame("INPUT 7 90"), 4), "ACK discarded 7",
     "S1: a 180 deg/tick yaw jump is rejected");
}

// S3: every authority tick lands in the replay ring with the snapshot field
// values, projected hash, rejection bucket and accepted inputs; export
// round-trips byte-exact and clip export restricts to a tick range.
void test_replay_ring_records_inputs() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));
  const std::uint32_t sid = a.session_id;

  const auto* empty_ring = host.replay_ring(sid);
  check(empty_ring != nullptr && empty_ring->size() == 0, "S3: ring starts empty");
  eq(a.send_frame(host, a.frame("INPUT 5 10"), 1), "ACK accepted 5", "S3: accepted input");
  eq(a.send_frame(host, a.frame("INPUT 5 900"), 1), "ACK discarded 5", "S3: rejected input");
  (void)a.snap(host.tick(2));

  const auto* ring = host.replay_ring(sid);
  check(ring != nullptr && ring->size() == 1, "S3: one ring entry per authority tick");
  std::uint32_t recorded_tick = 0;
  if (ring != nullptr && ring->size() == 1) {
    const auto& t = ring->ticks().front();
    recorded_tick = t.tick;
    check(t.rejected, "S3: a discarded proposal marks the tick rejected");
    check(t.fields.size() == 20, "S3: snapshot carries every schema field");
    check(t.fields.size() > 4 && t.fields[4] == 10, "S3: field 5 value recorded (p1_x=10)");
    bool saw_input = false;
    for (const auto& e : t.events)
      if (e.kind == poko::authority::ReplayEvent::Kind::input && e.detail == "5=10" && e.subject == 1)
        saw_input = true;
    check(saw_input, "S3: the accepted input is recorded as an input event");
  }

  const auto encoded = host.export_replay(sid);
  poko::authority::ReplayRing decoded;
  check(!encoded.empty() && poko::authority::decode_replay(encoded, decoded),
        "S3: exported replay decodes");
  check(decoded.size() == 1 && decoded.ticks().front().fields.size() == 20,
        "S3: decoded ring matches the recorded tick");
  const auto clip = host.export_replay_clip(sid, recorded_tick, recorded_tick + 1);
  poko::authority::ReplayRing clip_ring;
  check(!clip.empty() && poko::authority::decode_replay(clip, clip_ring) && clip_ring.size() == 1,
        "S3: clip export restricted to the tick range decodes");
  check(host.export_replay_clip(sid, recorded_tick + 10, recorded_tick + 11).empty(),
        "S3: an out-of-range clip export is empty");
}

// S2: the rule runner drives p<k>_score from each seated slot's own
// p<k>_x / p<k>_z, not the shared cube field.
void test_per_slot_scoring() {
  using poko::host::HostConfig;
  using poko::host::HostServer;
  HostConfig cfg;
  cfg.ticket_secret = "unit-test-secret";
  cfg.tick_hz = 1;
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  check(poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema).code ==
            poko::authority::PkbLoadError::Code::none,
        "S2: load demo schema");
  cfg.rule_source =
      "host 132 entity_at(tag_mask: i32, rank: i32) -> i32\n"
      "host 133 entity_transform(handle: i32, field: i32) -> i32\n"
      "fn tick(n: i32) -> i32 {\n"
      "  if entity_at(2, 0) == 0 { return 0; }\n"
      "  if entity_transform(entity_at(2, 0), 0) > 0 { return 2; }\n"
      "  return 1;\n"
      "}\n";
  auto host_up = std::make_unique<HostServer>(std::move(cfg));
  auto& host = *host_up;
  check(host.rule_loaded(), "S2: scoring rule compiles");
  check(host.add_slot(1, 0) && host.add_slot(2, 0), "S2: two slots");
  sign_in_as(host, "a:1", "alice-fb", 0);
  sign_in_as(host, "b:1", "bob-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));
  Client b;
  b.peer = "b:1";
  b.adopt_ticket(words(send(host, "b:1", "JOIN req-b-1", 1)));

  (void)a.snap(host.tick(1));
  // Seat 1 moves to p1_x=5 (within the 40 cm/tick cap).
  (void)a.send_frame(host, a.frame("INPUT 5 5"), 1);
  (void)a.snap(host.tick(2));
  const auto snap3 = a.snap(host.tick(3));
  const auto w = words(snap3);
  check(w.size() == 24, "S2: snapshot carries all fields");
  eq(w[11], "8=4", "S2: p1_score is 1 + 1 + 2 driven by p1_x=5");
  eq(w[15], "12=3", "S2: p2_score is 1 + 1 + 1 driven by p2_x=0");
}

// P1: the host steps the kinematic character itself. The validated p<k>_x /
// p<k>_z proposals are movement requests, not positions: the capsule walks
// at the controller's move speed (40 cm/tick at 30 Hz), a short request is
// honoured exactly, and an over-speed request is clamped by the physics step.
void test_host_physics_step() {
  using poko::host::HostConfig;
  using poko::host::HostServer;
  HostConfig cfg;
  cfg.tick_hz = 30;
  cfg.ticket_secret = "demo-secret";
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  check(poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema).code ==
            poko::authority::PkbLoadError::Code::none,
        "P1: load demo schema");
  auto host_up = std::make_unique<HostServer>(std::move(cfg));
  auto& host = *host_up;
  check(host.add_slot(1, 0), "P1: one slot");
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));
  (void)a.snap(host.tick(1));

  // A short request (10 cm < the 40 cm full step) resolves exactly.
  eq(a.send_frame(host, a.frame("INPUT 5 10"), 1), "ACK accepted 5", "P1: 10 cm request accepted");
  eq(words(a.snap(host.tick(2)))[8], "5=10", "P1: a short request moves exactly 10 cm");

  // Full-speed request: 40 cm in one 30 Hz tick (1200 cm/s move speed).
  eq(a.send_frame(host, a.frame("INPUT 5 50"), 2), "ACK accepted 5", "P1: 40 cm request accepted");
  eq(words(a.snap(host.tick(3)))[8], "5=50", "P1: the capsule walks the full 40 cm step");

  // A diagonal request inside the per-field rule cap still has a 56 cm
  // magnitude; the controller's 40 cm/tick speed clamps it, so the resolved
  // point is short of the requested (90, 10) but on the same ray.
  eq(a.send_frame(host, a.frame("INPUT 5 90"), 3), "ACK accepted 5", "P1: p1_x=90 accepted");
  eq(a.send_frame(host, a.frame("INPUT 6 10"), 3), "ACK accepted 6", "P1: p1_z=10 accepted");
  const auto w = words(a.snap(host.tick(4)));
  const auto parse_val = [](const std::string& word) {
    const auto pos = word.find('=');
    return pos == std::string::npos ? std::int64_t{-1000000}
                                    : static_cast<std::int64_t>(std::stoi(word.substr(pos + 1)));
  };
  const std::int64_t rx = parse_val(w[8]);
  const std::int64_t rz = parse_val(w[9]);
  check(rx >= 88 && rx <= 90, "P1: p1_x is clamped to the full 40 cm/tick step");
  check(rz >= 9 && rz <= 10, "P1: p1_z follows the same diagonal step");

  // Two more full steps: the capsule keeps moving exactly 40 cm/tick.
  check(a.send_frame(host, a.frame("INPUT 5 129"), 4).find("accepted") != std::string::npos,
        "P1: next p1_x step accepted");
  const auto w5 = words(a.snap(host.tick(5)));
  check(parse_val(w5[8]) >= 128 && parse_val(w5[8]) <= 129, "P1: second step advances ~40 cm");
}

// S4: the host session loop issues the activity-proof faucet challenge and
// posts a proven bucket's play payout to the ledger — the only mint path.
void test_host_economy_faucet() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));
  (void)a.snap(host.tick(1)); // tick 1 = 1000 ms: window 0 challenge issued

  const auto ask = [&]() { return words(a.send_frame(host, a.frame("CHALLENGE"), 1)); };
  const auto answer = [&](const std::string& id) {
    return words(a.send_frame(host, a.frame("FAUCET " + id + " 11 0 0 50 5000"), 1));
  };
  const auto c1 = ask();
  // OK CHALLENGE <id> <nonce_hex> <issued_at> <bucket>
  check(c1.size() == 6 && c1[0] == "OK" && c1[1] == "CHALLENGE" && c1[2] == "1" &&
            c1[3].size() == 32 && c1[4] == "1000" && c1[5] == "0",
        "S4: the session loop issued challenge 1 in bucket 0");
  // One kind and no displacement can never pass: refused, nothing minted.
  const auto bad = words(a.send_frame(host, a.frame("FAUCET 1 1 0 0 0 0"), 1));
  check(bad.size() >= 4 && bad[2] == "counted=0" && bad.back() == "err=unproven",
        "S4: an unproven answer is not counted");
  check(host.ledger().size() == 0, "S4: an unproven answer mints nothing");
  // A second answer to the same challenge is refused as a replay.
  const auto again = answer("1");
  check(again.size() >= 4 && again.back() == "err=replayed", "S4: a replayed answer is refused");

  // Windows 1..3 of bucket 0 (ticks 31, 61, 91): three counted answers meet
  // the 3-of-4 payout threshold on the fourth challenge, and the host posts
  // the play_payout transaction to its ledger.
  for (const std::uint64_t t : {std::uint64_t{31}, std::uint64_t{61}, std::uint64_t{91}}) {
    (void)a.snap(host.tick(t));
    const auto c = ask();
    check(c.size() == 6 && c[0] == "OK" && c[1] == "CHALLENGE",
          "S4: next window issued a challenge");
    const auto v = answer(c.size() > 2 ? c[2] : "0");
    check(v.size() >= 4 && v[2] == "counted=1" && v.back() == "err=none",
          "S4: a proven answer is counted");
  }
  check(host.ledger().size() == 1, "S4: the completed bucket posted one payout transaction");
  const auto dev = poko::economy::account_name(poko::economy::developer_account("poko"));
  check(host.ledger().balance(dev) == 5, "S4: the payout credited the developer account");
  check(host.ledger().transactions().front().type == poko::economy::TxType::play_payout,
        "S4: the ledger row is a play_payout");
}

// P3: the rule pack drives the host's character physics. A non-default
// hazard_pushback_cm pushes a seated player off the pillar at the origin and
// the resolved position crosses the authority boundary into the snapshot; the
// client's CharacterBody fed the same rule pack resolves the same centimetres
// (G2 parity).
void test_host_physics_rule_pack() {
  using poko::host::HostConfig;
  using poko::host::HostServer;
  HostConfig cfg;
  cfg.tick_hz = 30;
  cfg.ticket_secret = "demo-secret";
  cfg.firebase_project_id = poko::test_tokens::kTestProject;
  cfg.rsa_verify = poko::test_tokens::hmac_rsa_verify;
  cfg.unix_now = [] { return poko::test_tokens::kTestNow; };
  cfg.physics_rules = poko::physics::arena_demo_rules();
  cfg.physics_rules.hazard_pushback_cm = 37;  // non-default (arena default 15)
  check(poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema).code ==
            poko::authority::PkbLoadError::Code::none,
        "P3: load demo schema");
  auto host_up = std::make_unique<HostServer>(std::move(cfg));
  auto& host = *host_up;
  check(host.add_slot(1, 0), "P3: one slot");
  sign_in_as(host, "a:1", "alice-fb", 0);
  Client a;
  a.peer = "a:1";
  a.adopt_ticket(words(send(host, "a:1", "JOIN req-a-1", 1)));

  const auto parse_val = [](const std::string& word) {
    const auto pos = word.find('=');
    return pos == std::string::npos ? std::int64_t{-1000000}
                                    : static_cast<std::int64_t>(std::stoi(word.substr(pos + 1)));
  };
  // The player seats at the origin, inside the 125 cm hazard radius. Every
  // host tick with no movement request still takes the zero-length step, so
  // the rule-pack pushback moves the capsule 37 cm outward per tick until it
  // leaves the radius (0 -> 37 -> 74 -> 111 -> 148).
  std::int64_t prev = -1;
  bool saw_37 = false, saw_74 = false, saw_111 = false, saw_148 = false;
  for (int t = 1; t <= 6; ++t) {
    const auto w = words(a.snap(host.tick(t)));
    const std::int64_t x = parse_val(w[8]);
    const std::int64_t z = parse_val(w[9]);
    check(z == 0, "P3: hazard pushback stays on the +x radial");
    check(x >= prev, "P3: pushback only moves the player outward");
    check(x == 0 || x == 37 || x == 74 || x == 111 || x == 148,
          "P3: snapshot carries only rule-pack pushback positions");
    prev = x;
    if (x == 37) saw_37 = true;
    if (x == 74) saw_74 = true;
    if (x == 111) saw_111 = true;
    if (x == 148) saw_148 = true;
  }
  check(saw_37 && saw_74 && saw_111 && saw_148,
        "P3: non-default 37 cm pushback crosses the authority boundary");
  check(prev == 148, "P3: the player ejects once and then rests at 148 cm");

  // G2 parity: the client CharacterBody with the same rule pack and the same
  // zero-length requests lands on the host snapshot's centimetre position.
  poko::physics::CharacterRules rules = poko::physics::arena_demo_rules();
  rules.hazard_pushback_cm = 37;
  poko::physics::CharacterBody client(rules);
  std::int64_t cx = 0, cz = 0;
  for (int i = 0; i < 4; ++i) {
    poko::physics::CharacterBody::StepResult r;
    check(client.step(cx, cz, cx, cz, poko::math::Fixed::from_raw(2185), false, &r),
          "P3: client prediction step runs");
    cx = r.x_cm;
    cz = r.z_cm;
  }
  check(cx == prev && cz == 0, "P3: client prediction agrees with the host authority");
}

} // namespace

int main() {
  test_sign_in_and_gates();
  test_sign_in_rejects_unverified_tokens();
  test_sign_in_failure_cap();
  test_sign_in_ip_cap();
  test_sign_in_cap_invariants();
  test_launch_ticket_gate();
  test_join_two_clients_and_tick_broadcast();
  test_authority_policy_over_frames();
  test_slot_ownership();
  test_leave_and_seat_release();
  test_queue_then_drain();
  test_disconnected_session_expiry_releases_seat();
  test_reconnect();
  test_ack_bits();
  test_mute_rule_execution();
  test_mute_rule_capability_ceiling();
  test_default_movement_rules();
  test_replay_ring_records_inputs();
  test_per_slot_scoring();
  test_host_physics_step();
  test_host_physics_rule_pack();
  test_host_economy_faucet();
  test_chat_requires_signin();
  test_chat_relay_fanout();
  test_chat_rejects_oversize();
  test_chat_rate_one_per_tick();
  test_presence_transitions_emit_events();
  test_presence_push_on_transitions();
  test_seat_held_not_offline();
  test_stats_snapshot();
  if (errors == 0) std::cout << "host_test: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
