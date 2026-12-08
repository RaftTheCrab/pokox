from pathlib import Path
import struct


def replace_once(path: str, old: str, new: str) -> None:
    p = Path(path)
    text = p.read_text()
    count = text.count(old)
    if count != 1:
        raise RuntimeError(f"{path}: expected one anchor, found {count}")
    p.write_text(text.replace(old, new, 1))


# M38: release the platform seat when a disconnected session's reconnect
# window expires.  The reconnect.hpp changes (vector include, prune return
# type) were already applied in 22ed2d2; only host.hpp needs updating here.
replace_once(
    "server/host/include/poko/host/host.hpp",
    "    [[maybe_unused]] const auto pruned_reconnect_sessions = reconnect_.prune(now_sec);\n    drain_queue(out, now_sec);\n",
    "    drain_queue(out, now_sec);\n",
)

# Insert the seat-release loop immediately before tick()'s return.
# Locate the return relative to the unique introspection marker.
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
    "    // can expire here.  Their reserved platform seat must be released or\n"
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

# M38 regression test.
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

# H5: reject malformed UTF-8 before chat content reaches JSONL audit output.
replace_once(
    "server/mod/src/chat_report.cpp",
    (
        "bool has_control(std::string_view text) {\n"
        "  for (const char raw : text) {\n"
        "    const unsigned char c = static_cast<unsigned char>(raw);\n"
        "    if (c < 0x20 || c == 0x7f) return true;\n"
        "  }\n"
        "  return false;\n"
        "}\n"
    ),
    (
        "bool has_control_or_invalid_utf8(std::string_view text) {\n"
        "  std::size_t i = 0;\n"
        "  const auto continuation = [&text](std::size_t at) {\n"
        "    return at < text.size() &&\n"
        "           (static_cast<unsigned char>(text[at]) & 0xc0U) == 0x80U;\n"
        "  };\n"
        "  while (i < text.size()) {\n"
        "    const auto c = static_cast<unsigned char>(text[i]);\n"
        "    if (c < 0x20U || c == 0x7fU) return true;\n"
        "    if (c < 0x80U) { ++i; continue; }\n"
        "    if (c >= 0xc2U && c <= 0xdfU) {\n"
        "      if (!continuation(i + 1)) return true;\n"
        "      i += 2; continue;\n"
        "    }\n"
        "    if (c >= 0xe0U && c <= 0xefU) {\n"
        "      if (i + 2 >= text.size()) return true;\n"
        "      const auto c1 = static_cast<unsigned char>(text[i + 1]);\n"
        "      if (!continuation(i + 1) || !continuation(i + 2) ||\n"
        "          (c == 0xe0U && c1 < 0xa0U) || (c == 0xedU && c1 >= 0xa0U)) return true;\n"
        "      i += 3; continue;\n"
        "    }\n"
        "    if (c >= 0xf0U && c <= 0xf4U) {\n"
        "      if (i + 3 >= text.size()) return true;\n"
        "      const auto c1 = static_cast<unsigned char>(text[i + 1]);\n"
        "      if (!continuation(i + 1) || !continuation(i + 2) || !continuation(i + 3) ||\n"
        "          (c == 0xf0U && c1 < 0x90U) || (c == 0xf4U && c1 >= 0x90U)) return true;\n"
        "      i += 4; continue;\n"
        "    }\n"
        "    return true;\n"
        "  }\n"
        "  return false;\n"
        "}\n"
    ),
)
replace_once(
    "server/mod/src/chat_report.cpp",
    "  if (has_control(body)) {\n",
    "  if (has_control_or_invalid_utf8(body)) {\n",
)
replace_once(
    "server/mod/include/poko/mod/chat_report.hpp",
    (
        "// message and inherits that message's session, so a moderator always works a\n"
        "// report inside the session it happened in. Chat is per-sender rate limited.\n"
    ),
    (
        "// message and inherits that message's session, so a moderator always works a\n"
        "// report inside the session it happened in. Chat is per-sender rate limited,\n"
        "// and bodies must be control-free, well-formed UTF-8 before audit logging.\n"
    ),
)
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

# PMES seed corpus: a valid one-triangle v1 mesh (104 bytes).
replace_once(
    ".github/workflows/analysis.yml",
    (
        "              mkdir -p corpus_$h\n"
        "              ./fuzz_$h corpus_$h -max_total_time=240 -rss_limit_mb=2048 \\\n"
    ),
    (
        "              mkdir -p corpus_$h\n"
        "              if [ -d \"fuzz/corpus/$h\" ]; then cp -a \"fuzz/corpus/$h/.\" \"corpus_$h/\"; fi\n"
        "              ./fuzz_$h corpus_$h -max_total_time=240 -rss_limit_mb=2048 \\\n"
    ),
)

seed = bytearray(b"PMES")
seed += struct.pack("<IIII", 1, 3, 3, 24)
for vertex in (
    (-0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
    ( 0.5, -0.5, 0.0, 0.0, 0.0, 1.0),
    ( 0.0,  0.5, 0.0, 0.0, 0.0, 1.0),
):
    seed += struct.pack("<6f", *vertex)
seed += struct.pack("<III", 0, 1, 2)
assert len(seed) == 104, f"unexpected PMES seed size: {len(seed)}"
seed_path = Path("fuzz/corpus/pokomesh/seed.pmes")
seed_path.parent.mkdir(parents=True, exist_ok=True)
seed_path.write_bytes(bytes(seed))

# Trigger run 17.
ci = Path(".github/workflows/ci-once.yml")
ci.write_text(ci.read_text() + "\n# Run 17: validate M38, H5 and the PMES seed corpus\n")
