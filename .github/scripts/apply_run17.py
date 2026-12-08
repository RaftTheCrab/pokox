from pathlib import Path
import struct


def replace_once(path: str, old: str, new: str) -> None:
    p = Path(path)
    text = p.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: expected one anchor, found {count}")
    p.write_text(text.replace(old, new, 1))


# M38: let the host release seats for reconnect sessions that expire.
replace_once(
    "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    "#include <set>\n#include <string>\n",
    "#include <set>\n#include <string>\n#include <vector>\n",
)
replace_once(
    "server/matchmaker/include/poko/matchmaker/reconnect.hpp",
    '''  [[nodiscard]] std::size_t prune(std::uint64_t now_tick) {
    std::size_t removed = 0;
    for (auto it = sessions_.begin(); it != sessions_.end();) {
      const bool expired = !it->second.active ||
                           now_tick > it->second.last_accepted_tick + kReconnectWindowTicks;
      if (!expired) {
        ++it;
        continue;
      }
      erase_used_nonces(it->first);
      it = sessions_.erase(it);
      ++removed;
    }
    return removed;
  }
''',
    '''  [[nodiscard]] std::vector<std::uint32_t> prune(std::uint64_t now_tick) {
    std::vector<std::uint32_t> removed;
    for (auto it = sessions_.begin(); it != sessions_.end();) {
      const bool expired = !it->second.active ||
                           now_tick > it->second.last_accepted_tick + kReconnectWindowTicks;
      if (!expired) {
        ++it;
        continue;
      }
      const std::uint32_t session_id = it->first;
      erase_used_nonces(session_id);
      it = sessions_.erase(it);
      removed.push_back(session_id);
    }
    return removed;
  }
''',
)
replace_once(
    "server/host/include/poko/host/host.hpp",
    "    [[maybe_unused]] const auto pruned_reconnect_sessions = reconnect_.prune(now_sec);\n    drain_queue(out, now_sec);\n",
    "    drain_queue(out, now_sec);\n",
)

# Insert immediately before tick()'s return. Locating the return relative to
# the unique introspection marker avoids matching repeated closing braces.
host_path = Path("server/host/include/poko/host/host.hpp")
host = host_path.read_text()
marker = "\n  // Introspection for the banner, monitoring and the unit test.\n"
if host.count(marker) != 1:
    raise RuntimeError(f"host.hpp: expected one introspection marker, found {host.count(marker)}")
marker_at = host.index(marker)
return_at = host.rfind("    return out;\n", 0, marker_at)
if return_at < 0:
    raise RuntimeError("host.hpp: tick return not found before introspection marker")
insert = '''    // Active sessions were advanced above, so only disconnected sessions can
    // expire here. Their reserved platform seat must be released with the
    // host-side session or silent disconnects eventually exhaust platform CCU.
    for (const std::uint32_t session_id : reconnect_.prune(now_sec)) {
      const auto sit = sessions_.find(session_id);
      if (sit == sessions_.end() || !sit->second.clients.empty()) continue;
      const std::uint32_t slot_id = sit->second.slot_id;
      sessions_.erase(sit);
      [[maybe_unused]] const bool released = registry_.release(slot_key(slot_id));
    }
'''
host_path.write_text(host[:return_at] + insert + host[return_at:])

replace_once(
    "server/host/tests/unit/host_test.cpp",
    "void test_reconnect() {\n",
    '''void test_disconnected_session_expiry_releases_seat() {
  auto host_up = make_host(1);
  auto& host = *host_up;
  send(host, "a:1", "SIGNIN alice-fb", 0);
  starts_with(send(host, "a:1", "JOIN req-a-1", 1), "OK JOIN 1 ", "joined reserved session");
  host.peer_disconnected("a:1");
  check(host.session_clients(1) == 0, "dropped endpoint leaves no live session client");
  check(host.slot_players(1) == 1, "seat stays reserved during reconnect window");

  (void)host.tick(31);
  check(host.slot_players(1) == 1, "seat remains reserved at the reconnect boundary");
  (void)host.tick(32);
  check(host.slot_players(1) == 0, "expired reconnect reservation releases the seat");
  check(host.session_count() == 0, "expired disconnected session is removed");
}

void test_reconnect() {
''',
)
replace_once(
    "server/host/tests/unit/host_test.cpp",
    "  test_queue_then_drain();\n  test_reconnect();\n",
    "  test_queue_then_drain();\n  test_disconnected_session_expiry_releases_seat();\n  test_reconnect();\n",
)
replace_once(
    "server/matchmaker/tests/unit/reconnect_test.cpp",
    '  check(rf.prune(5045) == 2, "inactive and expired reconnect sessions pruned");\n',
    '  check(rf.prune(5045).size() == 2, "inactive and expired reconnect sessions pruned");\n',
)

# H5: reject malformed UTF-8 before chat content reaches JSONL audit output.
replace_once(
    "server/mod/src/chat_report.cpp",
    '''bool has_control(std::string_view text) {
  for (const char raw : text) {
    const unsigned char c = static_cast<unsigned char>(raw);
    if (c < 0x20 || c == 0x7f) return true;
  }
  return false;
}
''',
    '''bool has_control_or_invalid_utf8(std::string_view text) {
  std::size_t i = 0;
  const auto continuation = [&text](std::size_t at) {
    return at < text.size() &&
           (static_cast<unsigned char>(text[at]) & 0xc0U) == 0x80U;
  };
  while (i < text.size()) {
    const auto c = static_cast<unsigned char>(text[i]);
    if (c < 0x20U || c == 0x7fU) return true;
    if (c < 0x80U) { ++i; continue; }
    if (c >= 0xc2U && c <= 0xdfU) {
      if (!continuation(i + 1)) return true;
      i += 2;
      continue;
    }
    if (c >= 0xe0U && c <= 0xefU) {
      if (i + 2 >= text.size()) return true;
      const auto c1 = static_cast<unsigned char>(text[i + 1]);
      if (!continuation(i + 1) || !continuation(i + 2) ||
          (c == 0xe0U && c1 < 0xa0U) || (c == 0xedU && c1 >= 0xa0U)) return true;
      i += 3;
      continue;
    }
    if (c >= 0xf0U && c <= 0xf4U) {
      if (i + 3 >= text.size()) return true;
      const auto c1 = static_cast<unsigned char>(text[i + 1]);
      if (!continuation(i + 1) || !continuation(i + 2) || !continuation(i + 3) ||
          (c == 0xf0U && c1 < 0x90U) || (c == 0xf4U && c1 >= 0x90U)) return true;
      i += 4;
      continue;
    }
    return true;
  }
  return false;
}
''',
)
replace_once(
    "server/mod/src/chat_report.cpp",
    "  if (has_control(body)) {\n",
    "  if (has_control_or_invalid_utf8(body)) {\n",
)
replace_once(
    "server/mod/include/poko/mod/chat_report.hpp",
    "// message and inherits that message's session, so a moderator always works a\n// report inside the session it happened in. Chat is per-sender rate limited.\n",
    "// message and inherits that message's session, so a moderator always works a\n// report inside the session it happened in. Chat is per-sender rate limited,\n// and bodies must be control-free, well-formed UTF-8 before audit logging.\n",
)
replace_once(
    "server/identity/tests/unit/step_up_test.cpp",
    '''    check(chat.append("s1", "p1", "a\\nb", 100).error == ChatError::control_char,
          "control characters are refused");

    for (int i = 0; i < 4; ++i) {
''',
    '''    check(chat.append("s1", "p1", "a\\nb", 100).error == ChatError::control_char,
          "control characters are refused");
    check(chat.append("s1", "utf8", std::string("\\xff", 1), 100).error == ChatError::control_char,
          "a lone invalid UTF-8 byte is refused");
    check(chat.append("s1", "utf8", std::string("\\xc0\\xaf", 2), 100).error == ChatError::control_char,
          "an overlong UTF-8 sequence is refused");
    check(chat.append("s1", "utf8", std::string("\\xed\\xa0\\x80", 3), 100).error == ChatError::control_char,
          "a UTF-8 encoded surrogate is refused");
    check(chat.append("s1", "utf8", std::string("caf\\xc3\\xa9", 5), 100).ok(),
          "well-formed multi-byte UTF-8 is accepted");

    for (int i = 0; i < 4; ++i) {
''',
)

# Seed the PMES fuzzer with a valid one-triangle v1 mesh and copy curated
# corpora into the per-run writable corpus directory.
replace_once(
    ".github/workflows/analysis.yml",
    '''              mkdir -p corpus_$h
              ./fuzz_$h corpus_$h -max_total_time=240 -rss_limit_mb=2048 \\
''',
    '''              mkdir -p corpus_$h
              if [ -d "fuzz/corpus/$h" ]; then cp -a "fuzz/corpus/$h/." "corpus_$h/"; fi
              ./fuzz_$h corpus_$h -max_total_time=240 -rss_limit_mb=2048 \\
''',
)
seed = bytearray(b"PMES")
seed += struct.pack("<IIII", 1, 3, 3, 24)
for vertex in ((-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
               (0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
               (0.0, 0.5, 0.0, 0.0, 0.0, 1.0)):
    seed += struct.pack("<6f", *vertex)
seed += struct.pack("<III", 0, 1, 2)
if len(seed) != 104:
    raise RuntimeError(f"unexpected PMES seed size: {len(seed)}")
seed_path = Path("fuzz/corpus/pokomesh/seed.pmes")
seed_path.parent.mkdir(parents=True, exist_ok=True)
seed_path.write_bytes(seed)

ci = Path(".github/workflows/ci-once.yml")
ci.write_text(ci.read_text() + "\n# Run 17: validate M38, H5 and the PMES seed corpus\n")
