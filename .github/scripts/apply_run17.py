from pathlib import Path
import struct
import subprocess


def replace_once(path: str, old: str, new: str) -> None:
    p = Path(path)
    text = p.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: expected one anchor, found {count}")
    p.write_text(text.replace(old, new, 1))


# M38: consume the reconnect sessions pruned at this tick and release the
# reserved registry seat once their reconnect window has expired.
replace_once(
    "server/host/include/poko/host/host.hpp",
    "    [[maybe_unused]] const auto pruned_reconnect_sessions = reconnect_.prune(now_sec);\n    drain_queue(out, now_sec);\n",
    "    drain_queue(out, now_sec);\n",
)

host_path = Path("server/host/include/poko/host/host.hpp")
host = host_path.read_text()
marker = "\n  // Introspection for the banner, monitoring and the unit test.\n"
if host.count(marker) != 1:
    raise RuntimeError(
        f"host.hpp: expected one introspection marker, found {host.count(marker)}"
    )
marker_at = host.index(marker)
return_at = host.rfind("    return out;\n", 0, marker_at)
if return_at < 0:
    raise RuntimeError("host.hpp: tick return not found before introspection marker")
insert = (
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
host_path.write_text(host[:return_at] + insert + host[return_at:])

# M38 host-level regression test.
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

# H5 regression cases: malformed forms are refused and a valid multibyte body
# still passes. The production validator was already applied in 049cb949.
replace_once(
    "server/identity/tests/unit/step_up_test.cpp",
    (
        "    check(chat.append(\"s1\", \"p1\", \"a\\nb\", 100).error == ChatError::control_char,\n"
        "          \"control characters are refused\");\n"
        "\n"
        "    for (int i = 0; i < 4; ++i) {\n"
    ),
    (
        "    check(chat.append(\"s1\", \"p1\", \"a\\nb\", 100).error == ChatError::control_char,\n"
        "          \"control characters are refused\");\n"
        "    check(chat.append(\"s1\", \"utf8\", std::string(\"\\xff\", 1), 100).error == ChatError::control_char,\n"
        "          \"a lone invalid UTF-8 byte is refused\");\n"
        "    check(chat.append(\"s1\", \"utf8\", std::string(\"\\xc0\\xaf\", 2), 100).error == ChatError::control_char,\n"
        "          \"an overlong UTF-8 sequence is refused\");\n"
        "    check(chat.append(\"s1\", \"utf8\", std::string(\"\\xed\\xa0\\x80\", 3), 100).error == ChatError::control_char,\n"
        "          \"a UTF-8 encoded surrogate is refused\");\n"
        "    check(chat.append(\"s1\", \"utf8\", std::string(\"caf\\xc3\\xa9\", 5), 100).ok(),\n"
        "          \"well-formed multi-byte UTF-8 is accepted\");\n"
        "\n"
        "    for (int i = 0; i < 4; ++i) {\n"
    ),
)

# 049cb949 accidentally replaced the detailed analysis workflow with a reduced
# copy. Restore the last known-good workflow, then add corpus seeding only.
analysis = subprocess.check_output(
    ["git", "show", "964ad025be4468a9c0bf7258524c0c2455895101:.github/workflows/analysis.yml"],
    text=True,
)
old = (
    "              mkdir -p corpus_$h\n"
    "              ./fuzz_$h corpus_$h -max_total_time=240 -rss_limit_mb=2048 \\\n"
)
new = (
    "              mkdir -p corpus_$h\n"
    "              if [ -d \"fuzz/corpus/$h\" ]; then cp -a \"fuzz/corpus/$h/.\" \"corpus_$h/\"; fi\n"
    "              ./fuzz_$h corpus_$h -max_total_time=240 -rss_limit_mb=2048 \\\n"
)
if analysis.count(old) != 1:
    raise RuntimeError(f"analysis.yml: expected one corpus anchor, found {analysis.count(old)}")
Path(".github/workflows/analysis.yml").write_text(analysis.replace(old, new, 1))

# Valid one-triangle PokoMesh v1 seed (104 bytes).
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
seed_path = Path("fuzz/corpus/pokomesh/seed.pmes")
seed_path.parent.mkdir(parents=True, exist_ok=True)
seed_path.write_bytes(bytes(seed))
