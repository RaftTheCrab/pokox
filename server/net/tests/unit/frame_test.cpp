// NET-03 acceptance: replay rejected. Round-trip frames verify and parse;
// a bit-flip anywhere fails the HMAC and is dropped; a replayed seq is
// rejected; reordered in-window frames are accepted; a below-window seq is
// rejected; uint32 sequence wrap is handled; a wrong key fails.
#include "poko/net/frame.hpp"

#include <iostream>
#include <limits>

using namespace poko::net;

int main() {
  int errors = 0;
  auto check = [&](bool ok, const char* what) {
    if (!ok) { ++errors; std::cerr << "FAIL: " << what << "\n"; }
  };

  const std::vector<std::uint8_t> key(32, 0x42);
  std::deque<std::uint32_t> seen;

  FrameHeader header;
  header.session_id = 7;
  header.seq = 100;
  header.nonce = 0xCAFE;
  std::vector<std::uint8_t> payload{'h', 'i'};

  auto parse_seq = [&](std::uint32_t seq, std::deque<std::uint32_t>& window) {
    FrameHeader h = header;
    h.seq = seq;
    return unpack_frame(pack_frame(h, payload, key), key, window);
  };

  // Round-trip: pack then unpack yields the same header and payload.
  auto datagram = pack_frame(header, payload, key);
  check(datagram.size() == kHeaderBytes + payload.size() + kHmacBytes, "frame is header+payload+8-byte mac");
  auto parsed = unpack_frame(datagram, key, seen);
  check(parsed.ok, "fresh frame verifies");
  check(parsed.header.seq == 100 && parsed.header.session_id == 7, "header fields round-trip");
  check(parsed.payload == payload, "payload round-trips");

  // Replay: the exact same datagram is rejected.
  auto replayed = unpack_frame(datagram, key, seen);
  check(!replayed.ok && replayed.reject_reason.find("replay") != std::string::npos, "replayed frame rejected");

  // Tamper: flip one payload bit — HMAC mismatch, dropped.
  auto tampered = datagram;
  tampered[kHeaderBytes] ^= 0x01;
  std::deque<std::uint32_t> fresh;
  auto bad_mac = unpack_frame(tampered, key, fresh);
  check(!bad_mac.ok && bad_mac.reject_reason == "hmac mismatch", "tampered frame fails HMAC");

  // Wrong key: verification fails.
  std::vector<std::uint8_t> wrong_key(32, 0x99);
  auto wrong = unpack_frame(datagram, wrong_key, fresh);
  check(!wrong.ok, "wrong session key fails verification");

  // Arrival order does not define the floor. An unseen late frame inside the
  // 1024-sequence window is accepted, then rejected if replayed.
  std::deque<std::uint32_t> advanced;
  check(parse_seq(1000, advanced).ok, "first advancing frame accepted");
  check(parse_seq(1200, advanced).ok, "new high sequence accepted");
  check(parse_seq(1100, advanced).ok, "reordered in-window sequence accepted");
  const auto reordered_replay = parse_seq(1100, advanced);
  check(!reordered_replay.ok && reordered_replay.reject_reason.find("already seen") != std::string::npos,
        "reordered sequence still cannot replay");

  // The exact floor is newest - 1024 and is outside the window.
  const auto old_parsed = parse_seq(176, advanced); // 1200 - 176 == 1024
  check(!old_parsed.ok && old_parsed.reject_reason.find("below window") != std::string::npos,
        "exact-floor sequence rejected");

  // Serial ordering and duplicate checks survive UINT32_MAX -> 0.
  std::deque<std::uint32_t> wrapped;
  const auto max = std::numeric_limits<std::uint32_t>::max();
  check(parse_seq(max - 1, wrapped).ok, "pre-wrap sequence accepted");
  check(parse_seq(max, wrapped).ok, "maximum sequence accepted");
  check(parse_seq(0, wrapped).ok, "wrapped zero sequence accepted");
  check(parse_seq(1, wrapped).ok, "post-wrap sequence accepted");
  check(newest_sequence(wrapped) == 1, "post-wrap sequence is newest");
  check(parse_seq(max - 2, wrapped).ok, "late pre-wrap sequence inside window accepted");
  const auto wrapped_replay = parse_seq(max, wrapped);
  check(!wrapped_replay.ok && wrapped_replay.reject_reason.find("already seen") != std::string::npos,
        "pre-wrap sequence cannot replay after wrap");

  // Bad magic rejected even with a valid HMAC over the tampered bytes.
  std::deque<std::uint32_t> magic_seen;
  FrameHeader evil = header;
  evil.magic = 0x9; // packed into the low nibble; 0x9 is not the frame magic
  auto evil_datagram = pack_frame(evil, payload, key);
  auto evil_parsed = unpack_frame(evil_datagram, key, magic_seen);
  check(!evil_parsed.ok && evil_parsed.reject_reason == "bad magic or version", "bad magic rejected");

  if (errors) { std::cerr << errors << " failure(s)\n"; return 1; }
  std::cout << "frame tests passed\n";
  return 0;
}
