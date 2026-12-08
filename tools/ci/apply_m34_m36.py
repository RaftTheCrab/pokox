"""M34 and M36: exact-match edits with a committed report.

One-shot: the workflow that runs this deletes both files in the same commit.
Every edit must match exactly once or the script fails without writing.
"""
from pathlib import Path

HOST = Path("server/host/include/poko/host/host.hpp")
RECONNECT = Path("server/matchmaker/include/poko/matchmaker/reconnect.hpp")
REPORT = Path("docs/analysis/m34-m36-report.txt")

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


# M34: handle_datagram swept the registry on every datagram. admit(),
# platform_ccu() and ready_slots() each sweep internally, and tick()
# sweeps once per tick via heartbeat, so this call is redundant.
edit(
    HOST,
    """    const auto now_sec = now_tick / std::max<std::uint32_t>(1, cfg_.tick_hz);
    registry_.expire(now_sec);
    if (static_cast<std::size_t>(data[0]) ==""",
    """    const auto now_sec = now_tick / std::max<std::uint32_t>(1, cfg_.tick_hz);
    // M34: no expiry sweep here. Expiry is time-driven, not traffic-driven:
    // tick() sweeps once per tick through heartbeat, and admit(),
    // platform_ccu() and ready_slots() each sweep before they decide. A
    // sweep per datagram made expiry cost scale with packet rate.
    if (static_cast<std::size_t>(data[0]) ==""",
    "M34 drop per-datagram expire",
)

# M36: name the unit. The host passes seconds; the game plane counts
# authority ticks at tick_hz. Same trap as H1, in a third unit.
edit(
    RECONNECT,
    "    std::uint64_t resume_tick = 0;      // the game plane's resume point",
    """    // M36: this is whatever unit the caller passed to advance() and
    // register_session() — server/host passes SECONDS, while the game
    // plane counts authority ticks at tick_hz. Convert before using it as
    // a game-plane tick.
    std::uint64_t resume_tick = 0;      // same unit as last_accepted_tick""",
    "M36 name the resume_tick unit",
)

REPORT.parent.mkdir(parents=True, exist_ok=True)
REPORT.write_text("\n".join(log) + "\n", encoding="utf-8")
print("\n".join(log))
