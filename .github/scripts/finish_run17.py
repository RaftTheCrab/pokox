from pathlib import Path
import struct


def replace_once(path: str, old: str, new: str) -> None:
    p = Path(path)
    text = p.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: expected one anchor, found {count}")
    p.write_text(text.replace(old, new, 1))


# M38: consume the reconnect sessions pruned at this tick and release the
# reserved registry seat once their reconnect window has expired. The prune is
# deliberately after live sessions advance, so connected sessions refresh their
# resume point before the expiry check.
host_path = Path("server/host/include/poko/host/host.hpp")
host = host_path.read_text()
unused_prune = "    [[maybe_unused]] const auto pruned_reconnect_sessions = reconnect_.prune(now_sec);\n"
if unused_prune in host:
    host = host.replace(unused_prune, "", 1)

prune_block = (
    "    // Active sessions were advanced above, so only disconnected sessions\n"
    "    // can expire here. Their reserved platform seat must be released or\n"
    "    // silent disconnects eventually exhaust platform CCU.\n"
    "    for (const std::uint32_t session_id : reconnect_.prune(now_sec)) {\n"
    "      const auto sit = sessions_.find(session_id);\n"
    "      if (sit == sessions_.end() || !sit->second.clients.empty()) continue;\n"
    "      const std::uint32_t slot_id = sit->second.slot_id;\n"
    "      sessions_.erase(sit);\n"
    "      [[maybe_unused]] const bool released = registry_.release(slot_key(slot_id));\n"
    "    }\n"
)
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


# M38 host-level regression test: a silent disconnect keeps the seat during the
# reconnect window and releases it once the window expires.
host_test_path = Path("server/host/tests/unit/host_test.cpp")
host_test = host_test_path.read_text()
if "test_disconnected_session_expiry_releases_seat" not in host_test:
    replace_once(
        "server/host/tests/unit/host_test.cpp",
        "void test_reconnect() {\n",
        (
            "void test_disconnected_session_expiry_releases_seat() {\n"
            "  auto host_up = make_host(1);\n"
            "  auto& host = *host_up;\n"
            "  send(host, \"a:1\", \"SIGNIN alice-fb\", 0);\n"
            "  starts_with(send(host, \"a:1\", \"JOIN req-a-1\", 1), \"OK JOIN 1 \",\n"
            "              \"joined reserved session\");\n"
            "  host.peer_disconnected(\"a:1\");\n"
            "  check(host.session_clients(1) == 0,\n"
            "        \"dropped endpoint leaves no live session client\");\n"
            "  check(host.slot_players(1) == 1,\n"
            "        \"seat stays reserved during reconnect window\");\n"
            "\n"
            "  (void)host.tick(31);\n"
            "  check(host.slot_players(1) == 1,\n"
            "        \"seat remains reserved at the reconnect boundary\");\n"
            "  (void)host.tick(32);\n"
            "  check(host.slot_players(1) == 0,\n"
            "        \"expired reconnect reservation releases the seat\");\n"
            "  check(host.session_count() == 0,\n"
            "        \"expired disconnected session is removed\");\n"
            "}\n"
            "\n"
            "void test_reconnect() {\n"
        ),
    )
    replace_once(
        "server/host/tests/unit/host_test.cpp",
        "  test_queue_then_drain();\n  test_reconnect();\n",
        "  test_queue_then_drain();\n  test_disconnected_session_expiry_releases_seat();\n  test_reconnect();\n",
    )


# H5 regression cases: malformed UTF-8 is refused and a valid multibyte body
# still passes. The production validator was already applied earlier.
step_path = Path("server/identity/tests/unit/step_up_test.cpp")
step = step_path.read_text()
if "a lone invalid UTF-8 byte is refused" not in step:
    replace_once(
        "server/identity/tests/unit/step_up_test.cpp",
        (
            "    check(chat.append(\"s1\", \"p1\", \"a\\\\nb\", 100).error == ChatError::control_char,\n"
            "          \"control characters are refused\");\n"
            "\n"
            "    for (int i = 0; i < 4; ++i) {\n"
        ),
        (
            "    check(chat.append(\"s1\", \"p1\", \"a\\\\nb\", 100).error == ChatError::control_char,\n"
            "          \"control characters are refused\");\n"
            "    check(chat.append(\"s1\", \"utf8\", std::string(\"\\\\xff\", 1), 100).error == ChatError::control_char,\n"
            "          \"a lone invalid UTF-8 byte is refused\");\n"
            "    check(chat.append(\"s1\", \"utf8\", std::string(\"\\\\xc0\\\\xaf\", 2), 100).error == ChatError::control_char,\n"
            "          \"an overlong UTF-8 sequence is refused\");\n"
            "    check(chat.append(\"s1\", \"utf8\", std::string(\"\\\\xed\\\\xa0\\\\x80\", 3), 100).error == ChatError::control_char,\n"
            "          \"a UTF-8 encoded surrogate is refused\");\n"
            "    check(chat.append(\"s1\", \"utf8\", std::string(\"caf\\\\xc3\\\\xa9\", 5), 100).ok(),\n"
            "          \"well-formed multi-byte UTF-8 is accepted\");\n"
            "\n"
            "    for (int i = 0; i < 4; ++i) {\n"
        ),
    )


# PMES fuzz corpus seed support. The committed generator keeps the seed
# reproducible; the binary seed lets the corpus copy path work even if the
# generator step is skipped or later removed.
corpus_dir = Path("fuzz/corpus/pokomesh")
corpus_dir.mkdir(parents=True, exist_ok=True)
seed = bytearray(b"PMES")
seed += struct.pack("<IIII", 1, 3, 3, 24)
for vertex in (
    (-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
    (0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
    (0.0, 0.5, 0.0, 0.0, 0.0, 1.0),
):
    seed += struct.pack("<6f", *vertex)
seed += struct.pack("<III", 0, 1, 2)
assert len(seed) == 104, f"unexpected PMES seed size: {len(seed)}"
(corpus_dir / "seed.pmes").write_bytes(bytes(seed))

Path("fuzz/corpus/make_seeds.py").write_text(
    '''from pathlib import Path\nimport struct\n\n\ndef write_pokomesh_seed() -> None:\n    seed = bytearray(b"PMES")\n    seed += struct.pack("<IIII", 1, 3, 3, 24)\n    for vertex in (\n        (-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),\n        (0.5, -0.5, 0.0, 0.0, 0.0, 1.0),\n        (0.0, 0.5, 0.0, 0.0, 0.0, 1.0),\n    ):\n        seed += struct.pack("<6f", *vertex)\n    seed += struct.pack("<III", 0, 1, 2)\n    assert len(seed) == 104\n    out = Path(__file__).resolve().parent / "pokomesh" / "seed.pmes"\n    out.parent.mkdir(parents=True, exist_ok=True)\n    out.write_bytes(bytes(seed))\n\n\nif __name__ == "__main__":\n    write_pokomesh_seed()\n'''
)
