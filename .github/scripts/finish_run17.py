from pathlib import Path
import struct


def replace_once(path: str, old: str, new: str) -> None:
    p = Path(path)
    text = p.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: expected one anchor, found {count}")
    p.write_text(text.replace(old, new, 1))


# ---- M38: release the reserved seat once a disconnected session's reconnect
# window has expired. prune() already returns the expired ids; the host just
# never consumed them.
host_path = Path("server/host/include/poko/host/host.hpp")
host = host_path.read_text()
unused_prune = "    [[maybe_unused]] const auto pruned_reconnect_sessions = reconnect_.prune(now_sec);\n"
if unused_prune in host:
    host = host.replace(unused_prune, "", 1)

prune_block = r"""    // Active sessions were advanced above, so only disconnected sessions
    // can expire here. Their reserved platform seat must be released or
    // silent disconnects eventually exhaust platform CCU.
    for (const std::uint32_t session_id : reconnect_.prune(now_sec)) {
      const auto sit = sessions_.find(session_id);
      if (sit == sessions_.end() || !sit->second.clients.empty()) continue;
      const std::uint32_t slot_id = sit->second.slot_id;
      sessions_.erase(sit);
      [[maybe_unused]] const bool released = registry_.release(slot_key(slot_id));
    }
"""
if prune_block not in host:
    marker = "\n  // Introspection for the banner, monitoring and the unit test.\n"
    if host.count(marker) != 1:
        raise RuntimeError(f"host.hpp: expected one introspection marker, found {host.count(marker)}")
    marker_at = host.index(marker)
    return_at = host.rfind("    return out;\n", 0, marker_at)
    if return_at < 0:
        raise RuntimeError("host.hpp: tick return not found before introspection marker")
    host = host[:return_at] + prune_block + host[return_at:]
host_path.write_text(host)


# ---- M38 host-level regression test.
host_test_path = Path("server/host/tests/unit/host_test.cpp")
if "test_disconnected_session_expiry_releases_seat" not in host_test_path.read_text():
    new_test = r"""void test_disconnected_session_expiry_releases_seat() {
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
"""
    replace_once(str(host_test_path), "void test_reconnect() {\n", new_test)
    replace_once(
        str(host_test_path),
        "  test_queue_then_drain();\n  test_reconnect();\n",
        "  test_queue_then_drain();\n  test_disconnected_session_expiry_releases_seat();\n  test_reconnect();\n",
    )


# ---- H5 regression cases: malformed UTF-8 refused, well-formed accepted.
# Raw strings: the C++ source contains a literal backslash followed by n / x.
step_path = Path("server/identity/tests/unit/step_up_test.cpp")
if "a lone invalid UTF-8 byte is refused" not in step_path.read_text():
    old = r'''    check(chat.append("s1", "p1", "a\nb", 100).error == ChatError::control_char,
          "control characters are refused");

    for (int i = 0; i < 4; ++i) {
'''
    new = r'''    check(chat.append("s1", "p1", "a\nb", 100).error == ChatError::control_char,
          "control characters are refused");
    check(chat.append("s1", "utf8", std::string("\xff", 1), 100).error == ChatError::control_char,
          "a lone invalid UTF-8 byte is refused");
    check(chat.append("s1", "utf8", std::string("\xc0\xaf", 2), 100).error == ChatError::control_char,
          "an overlong UTF-8 sequence is refused");
    check(chat.append("s1", "utf8", std::string("\xed\xa0\x80", 3), 100).error == ChatError::control_char,
          "a UTF-8 encoded surrogate is refused");
    check(chat.append("s1", "utf8", std::string("caf\xc3\xa9", 5), 100).ok(),
          "well-formed multi-byte UTF-8 is accepted");

    for (int i = 0; i < 4; ++i) {
'''
    replace_once(str(step_path), old, new)


# ---- PMES fuzz corpus seed (104 bytes) plus a reproducible generator.
def pmes_seed() -> bytes:
    seed = bytearray(b"PMES")
    seed += struct.pack("<IIII", 1, 3, 3, 24)
    for vertex in (
        (-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
        (0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
        (0.0, 0.5, 0.0, 0.0, 0.0, 1.0),
    ):
        seed += struct.pack("<6f", *vertex)
    seed += struct.pack("<III", 0, 1, 2)
    if len(seed) != 104:
        raise RuntimeError(f"unexpected PMES seed size: {len(seed)}")
    return bytes(seed)


corpus_dir = Path("fuzz/corpus/pokomesh")
corpus_dir.mkdir(parents=True, exist_ok=True)
(corpus_dir / "seed.pmes").write_bytes(pmes_seed())

Path("fuzz/corpus/make_seeds.py").write_text(r'''"""Regenerate the checked-in fuzz seed corpora. Run from anywhere."""
from pathlib import Path
import struct


def write_pokomesh_seed() -> None:
    seed = bytearray(b"PMES")
    seed += struct.pack("<IIII", 1, 3, 3, 24)
    for vertex in (
        (-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
        (0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
        (0.0, 0.5, 0.0, 0.0, 0.0, 1.0),
    ):
        seed += struct.pack("<6f", *vertex)
    seed += struct.pack("<III", 0, 1, 2)
    assert len(seed) == 104
    out = Path(__file__).resolve().parent / "pokomesh" / "seed.pmes"
    out.parent.mkdir(parents=True, exist_ok=True)
    out.write_bytes(bytes(seed))


if __name__ == "__main__":
    write_pokomesh_seed()
''')
