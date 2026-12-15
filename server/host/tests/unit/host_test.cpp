// DEMO-01 acceptance: the host wraps all four server libraries into one
// protocol state machine. Driven without a socket: every call takes server
// time, so the test is deterministic. Covers sign-in gating, allocation,
// queued-then-drained admission, the tick broadcast both clients agree on,
// authority policy over framed INPUT, frame rejection (wrong key, replay,
// garbage), seat release on LEAVE, and reconnect (new endpoint, reused
// nonce refused, ended session refused).
#include "poko/host/host.hpp"

#include "poko/net/frame.hpp"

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

std::unique_ptr<poko::host::HostServer> make_host(std::uint32_t slots, std::uint64_t first_session_id = 1) {
  poko::host::HostConfig cfg;
  cfg.tick_hz = 1; // seconds are ticks: easy deterministic time
  cfg.ticket_secret = "demo-secret";
  const auto err = poko::authority::load_pkb_schema(poko::host::kDemoSchemaText, cfg.schema);
  check(err.code == poko::authority::PkbLoadError::Code::none, "demo schema parses");
  auto host = std::make_unique<poko::host::HostServer>(std::move(cfg), first_session_id);
  for (std::uint32_t i = 1; i <= slots; ++i) check(host->add_slot(i, 0), "slot registered");
  return host;
}

void test_sign_in_and_gates() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  eq(send(host, "a:1", "SIGNIN alice-fb", 0), "OK SIGNIN u-000000000001", "sign-in mints u-1");
  eq(send(host, "a:1", "SIGNIN alice-fb", 0), "OK SIGNIN u-000000000001", "sign-in idempotent");
  eq(send(host, "b:1", "SIGNIN bob-fb", 0), "OK SIGNIN u-000000000002", "second account u-2");
  eq(send(host, "c:1", "SIGNIN", 0), "ERR missing-uid", "empty uid refused");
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
  send(host, "a:1", "SIGNIN alice-fb", 0);
  send(host, "b:1", "SIGNIN bob-fb", 0);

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
  send(host, "a:1", "SIGNIN alice-fb", 0);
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
  send(host, "a:1", "SIGNIN alice-fb", 0);
  send(host, "b:1", "SIGNIN bob-fb", 0);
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
  send(host, "a:1", "SIGNIN alice-fb", 0);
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
  send(host, "a:1", "SIGNIN alice-fb", 0);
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
  send(host, "a:1", "SIGNIN alice-fb", 0);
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
  send(host, "a:1", "SIGNIN alice-fb", 0);
  const auto w = words(send(host, "a:1", "JOIN req-a-1", 1));
  const std::string session = w[2];
  const std::string nonce = w[5];

  // RECONNECT is authenticated and bound to both the user and the exact
  // outstanding nonce. Neither another user nor a made-up nonce can evict
  // the live endpoint or consume Alice's credential.
  send(host, "x:1", "SIGNIN bob-fb", 2);
  eq(send(host, "x:1", "RECONNECT " + session + " " + nonce, 3), "ERR reconnect",
     "another signed-in user cannot steal the session");
  host.peer_disconnected("x:1");

  send(host, "b:1", "SIGNIN alice-fb", 3);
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
  send(host, "c:1", "SIGNIN alice-fb", 7);
  eq(send(host, "c:1", "RECONNECT " + session + " " + nonce, 7), "ERR reconnect", "reused nonce refused");
  eq(send(host, "b:1", "LEAVE", 8), "OK LEAVE", "resumed client can leave");
  send(host, "d:1", "SIGNIN alice-fb", 9);
  eq(send(host, "d:1", "RECONNECT " + session + " " + w2[5], 9), "ERR reconnect",
     "ended session refuses reconnect");
}

// M33: the reply header acks the highest seq seen and sets bit i for seq
// ack-1-i. Pinned here because ack_bits_of was rewritten from 32 scans of
// the window to one pass, and nothing else checks the header bits.
void test_ack_bits() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  send(host, "a:1", "SIGNIN alice-fb", 0);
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

  send(host, "a:1", "SIGNIN alice-fb", 0);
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

} // namespace

int main() {
  test_sign_in_and_gates();
  test_join_two_clients_and_tick_broadcast();
  test_authority_policy_over_frames();
  test_slot_ownership();
  test_leave_and_seat_release();
  test_queue_then_drain();
  test_disconnected_session_expiry_releases_seat();
  test_reconnect();
  test_ack_bits();
  test_mute_rule_execution();
  if (errors == 0) std::cout << "host_test: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
