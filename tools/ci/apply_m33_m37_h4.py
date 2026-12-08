"""M33, M37 and the H4 locale regression test: exact-match edits.

One-shot: the workflow that runs this deletes both files in the same commit.
Every edit must match exactly once; a failed edit is recorded, never guessed.
"""
from pathlib import Path

HOST = Path("server/host/include/poko/host/host.hpp")
STEP_UP = Path("server/identity/tests/unit/step_up_test.cpp")
REPORT = Path("docs/analysis/m33-m37-h4-report.txt")

log = []


def edit(path: Path, old: str, new: str, label: str) -> bool:
    if not path.exists():
        log.append(f"MISS {label}: {path} not found")
        return False
    text = path.read_text(encoding="utf-8")
    n = text.count(old)
    if n != 1:
        log.append(f"FAIL {label}: expected 1 match, found {n}")
        return False
    path.write_text(text.replace(old, new, 1), encoding="utf-8")
    log.append(f"OK   {label}")
    return True


# ---- M33: one pass over the seen window instead of 32 std::find scans ----
edit(
    HOST,
    """    std::uint32_t bits = 0;
    for (std::uint32_t i = 0; i < 32; ++i) {
      const std::uint32_t s = ack - 1 - i; // wraps naturally; 0 is never a seq
      if (s != 0 && std::find(seen.begin(), seen.end(), s) != seen.end()) bits |= (1u << i);
    }
    return bits;""",
    """    // M33: one pass over the window (up to 1,024 entries) instead of 32
    // std::find scans of it. Bit i means seq ack-1-i was seen; the unsigned
    // distance wraps exactly like the old ack-1-i did, and 0 is never a seq.
    std::uint32_t bits = 0;
    for (const std::uint32_t s : seen) {
      const std::uint32_t distance = ack - s;
      if (s != 0 && distance >= 1 && distance <= 32) bits |= (1u << (distance - 1));
    }
    return bits;""",
    "M33 ack_bits_of single pass",
)

# ---- M37: one helper for every way an endpoint leaves a session ----
edit(
    HOST,
    """  void leave(Peer& p, const std::string& peer_key) {""",
    """  // M37: the one place an endpoint leaves a session. keep_seat drops only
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

  void leave(Peer& p, const std::string& peer_key) {""",
    "M37 add detach_endpoint",
)

edit(
    HOST,
    """        if (p.client_id != 0) sit->second.game.authority().remove_client(p.client_id);
        sit->second.clients.erase(peer_key);
        sit->second.user_clients.erase(user_id);""",
    """        detach_endpoint(sit->second, peer_key, user_id, p.client_id, /*keep_seat=*/false);""",
    "M37 leave uses detach_endpoint",
)

edit(
    HOST,
    """        sit->second.clients.erase(peer_key);
        if (pit->second.user_id.empty() && pit->second.client_id != 0)
          sit->second.game.authority().remove_client(pit->second.client_id);""",
    """        detach_endpoint(sit->second, peer_key, pit->second.user_id, pit->second.client_id,
                        /*keep_seat=*/true);""",
    "M37 peer_disconnected uses detach_endpoint",
)

edit(
    HOST,
    """        if (session_it != sessions_.end()) session_it->second.clients.erase(it->first);""",
    """        if (session_it != sessions_.end())
          detach_endpoint(session_it->second, it->first, user, it->second.client_id, /*keep_seat=*/true);""",
    "M37 reconnect eviction uses detach_endpoint",
)

# ---- H4 regression: a comma-decimal global locale must not leak ----
if STEP_UP.exists():
    text = STEP_UP.read_text(encoding="utf-8")
    if "#include <locale>" in text:
        log.append("OK   H4 <locale> already included")
    else:
        idx = text.find("#include <")
        if idx < 0:
            log.append("FAIL H4 include: no system include found")
        else:
            STEP_UP.write_text(text[:idx] + "#include <locale>\n" + text[idx:], encoding="utf-8")
            log.append("OK   H4 add <locale>")

edit(
    STEP_UP,
    """    const std::string week = audit_json(at_target, "2026-W49");""",
    """    {
      // H4: the audit JSON is defined in the classic locale. Install a
      // comma-decimal global locale (no system locale needed) and the
      // published line must be byte-identical.
      struct CommaDecimal : std::numpunct<char> {
        char do_decimal_point() const override { return ','; }
      };
      const std::string baseline = audit_json(at_target, "2026-W49");
      const std::locale previous =
          std::locale::global(std::locale(std::locale::classic(), new CommaDecimal));
      const std::string localized = audit_json(at_target, "2026-W49");
      std::locale::global(previous);
      check(localized == baseline, "H4: a comma-decimal global locale does not change the audit JSON");
    }
    const std::string week = audit_json(at_target, "2026-W49");""",
    "H4 locale regression test",
)

REPORT.parent.mkdir(parents=True, exist_ok=True)
REPORT.write_text("\n".join(log) + "\n", encoding="utf-8")
print("\n".join(log))
