"""M33 regression test: pin the ack / ack_bits the host puts on reply frames.

One-shot: the workflow that runs this deletes both files in the same commit.
"""
from pathlib import Path

TEST = Path("server/host/tests/unit/host_test.cpp")
REPORT = Path("docs/analysis/m33-test-report.txt")
log = []


def edit(path: Path, old: str, new: str, label: str) -> None:
    text = path.read_text(encoding="utf-8")
    n = text.count(old)
    if n != 1:
        log.append(f"FAIL {label}: expected 1 match, found {n}")
        return
    path.write_text(text.replace(old, new, 1), encoding="utf-8")
    log.append(f"OK   {label}")


edit(
    TEST,
    """} // namespace

int main() {""",
    """// M33: the reply header acks the highest seq seen and sets bit i for seq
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

} // namespace

int main() {""",
    "M33 add test_ack_bits",
)

edit(
    TEST,
    """  test_reconnect();
  if (errors == 0)""",
    """  test_reconnect();
  test_ack_bits();
  if (errors == 0)""",
    "M33 call test_ack_bits",
)

text = TEST.read_text(encoding="utf-8")
if "#include <deque>" not in text:
    TEST.write_text(text.replace("#include <iostream>\n", "#include <deque>\n#include <iostream>\n", 1), encoding="utf-8")
    log.append("OK   M33 add <deque>")

REPORT.parent.mkdir(parents=True, exist_ok=True)
REPORT.write_text("\n".join(log) + "\n", encoding="utf-8")
print("\n".join(log))
