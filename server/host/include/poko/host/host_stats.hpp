// P6 D1: the host's in-process observability layer.
//
// HostStats is the snapshot the evidence layer reads: a tick-duration
// histogram (whole milliseconds, bucketed), per-slot CCU, join/leave counts
// and error counters by class. It is a plain struct with a one-line
// render_to_text() — the metrics egress is that line on the host's own
// stdout (periodically, from main.cpp); there is deliberately no new HTTP
// listener. RateLimitedLog is the fixed-budget limiter the hot-path log
// lines obey: over budget the line is dropped and the drop count is
// summarized when the interval rolls, so a flood costs a bounded number of
// writes and never a line per datagram.
#ifndef POKO_HOST_HOST_STATS_HPP
#define POKO_HOST_HOST_STATS_HPP

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>

namespace poko::host {

// Error classes, in the order render_to_text() prints them. malformed:
// structurally broken datagrams (empty, oversize, unparseable). unauthenticated:
// game frames and verbs from peers without credentials (the silence paths).
// sign_in: refused sign-in attempts (every refuse_sign_in funnel).
// rejected: well-formed verbs the host refuses with an explicit "ERR" reply.
enum class HostErrKind : std::uint32_t { malformed = 0, unauthenticated, sign_in, rejected };
inline constexpr std::size_t kHostErrKinds = 4;

// Bucket i holds ticks that took exactly i whole milliseconds; the last
// bucket holds everything >= its index (15 ms at 16 buckets).
inline constexpr std::size_t kTickHistBuckets = 16;

// Indexed by numeric slot id (1-based; [0] stays unused). The registry caps
// platform slots at 3 per game; the array leaves headroom for tests.
inline constexpr std::size_t kMaxStatSlots = 8;

[[nodiscard]] inline std::size_t tick_hist_bucket(std::chrono::steady_clock::duration elapsed) {
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(elapsed).count();
  if (ms <= 0) return 0;
  const auto u = static_cast<std::uint64_t>(ms);
  return u >= kTickHistBuckets ? kTickHistBuckets - 1 : static_cast<std::size_t>(u);
}

struct HostStats {
  std::array<std::uint64_t, kTickHistBuckets> tick_ms_hist{};
  std::uint64_t ticks = 0;
  std::uint64_t joins = 0;
  std::uint64_t leaves = 0;
  std::array<std::uint64_t, kHostErrKinds> errors{};
  std::array<std::uint32_t, kMaxStatSlots> slot_ccu{};
  std::uint32_t sessions = 0;
  std::uint32_t peers = 0;
  // OD-6 D3: the retained replay-guard size (ReconnectFlow::used_nonces_)
  // and the allocator's in-use/arena totals, so every burn-in can separate
  // retained-set growth from allocator drift without a profiler attached.
  std::uint64_t used_nonces = 0;
  std::uint64_t mem_in_use = 0;  // glibc mallinfo2 uordblks (0 when unavailable)
  std::uint64_t mem_arena = 0;   // glibc mallinfo2 arena (0 when unavailable)

  // One structured line, no trailing newline: "stats" key=value fields, the
  // histogram and ccu lists emitting only their nonzero buckets ("-" when
  // empty). The shape is asserted by host_test.
  [[nodiscard]] std::string render_to_text() const {
    std::string out = "stats tick_ms_hist=";
    bool any = false;
    for (std::size_t i = 0; i < kTickHistBuckets; ++i) {
      if (tick_ms_hist[i] == 0) continue;
      if (any) out.push_back(',');
      out += std::to_string(i) + ":" + std::to_string(tick_ms_hist[i]);
      any = true;
    }
    if (!any) out.push_back('-');
    out += " ticks=" + std::to_string(ticks);
    out += " joins=" + std::to_string(joins);
    out += " leaves=" + std::to_string(leaves);
    static const char* kErrNames[kHostErrKinds] = {"malformed", "unauthenticated", "sign_in", "rejected"};
    for (std::size_t k = 0; k < kHostErrKinds; ++k)
      out += std::string(" err_") + kErrNames[k] + "=" + std::to_string(errors[k]);
    out += " ccu=";
    any = false;
    for (std::size_t s = 1; s < kMaxStatSlots; ++s) {
      if (slot_ccu[s] == 0) continue;
      if (any) out.push_back(',');
      out += std::to_string(s) + ":" + std::to_string(slot_ccu[s]);
      any = true;
    }
    if (!any) out.push_back('-');
    out += " sessions=" + std::to_string(sessions);
    out += " peers=" + std::to_string(peers);
    out += " used_nonces=" + std::to_string(used_nonces);
    out += " mem_in_use=" + std::to_string(mem_in_use);
    out += " mem_arena=" + std::to_string(mem_arena);
    return out;
  }
};

// P6 D1: fixed budget per interval, overflow summarized. The hot-path caller
// prints a line only when allow() says so; when an interval rolls with drops
// accumulated, the summary is delivered exactly once — by whichever call
// observes the roll first: the event path (allow) or the idle path
// (take_pending_summary, which the main loop calls every iteration so a
// flood that ends inside one interval still gets its summary printed).
struct LogDecision {
  bool emit = false;
  bool summary = false;        // emit is the drop summary, not the event's line
  std::uint64_t dropped = 0;   // lines dropped over the interval that just rolled
};

class RateLimitedLog {
public:
  RateLimitedLog() = default;
  RateLimitedLog(std::uint32_t budget, std::uint64_t interval_ms)
      : budget_(budget), interval_ms_(interval_ms == 0 ? 1 : interval_ms) {}

  [[nodiscard]] LogDecision allow(std::uint64_t now_ms) {
    maybe_roll(now_ms);
    if (pending_valid_) {
      pending_valid_ = false; // the summary rides the first event of the new interval
      return {true, true, pending_dropped_};
    }
    if (used_ < budget_) {
      ++used_;
      return {true, false, 0};
    }
    ++dropped_;
    ++total_dropped_;
    return {};
  }

  // The idle-path flush: no budget consumed, no event needed. Safe to call
  // every loop iteration; returns a decision only once per interval roll.
  [[nodiscard]] LogDecision take_pending_summary(std::uint64_t now_ms) {
    maybe_roll(now_ms);
    if (!pending_valid_) return {};
    pending_valid_ = false;
    return {true, true, pending_dropped_};
  }

  // Total lines dropped across all intervals so far (never reset).
  [[nodiscard]] std::uint64_t overflow() const { return total_dropped_; }

private:
  void maybe_roll(std::uint64_t now_ms) {
    const std::uint64_t slot = now_ms / interval_ms_;
    if (slot == slot_ && !first_call_) return;
    slot_ = slot;
    used_ = 0;
    pending_dropped_ = dropped_;
    pending_valid_ = dropped_ > 0;
    dropped_ = 0;
    first_call_ = false;
  }

  std::uint32_t budget_ = 0;
  std::uint64_t interval_ms_ = 1;
  std::uint64_t slot_ = 0;
  std::uint32_t used_ = 0;
  std::uint64_t dropped_ = 0;
  std::uint64_t pending_dropped_ = 0;
  bool pending_valid_ = false;
  std::uint64_t total_dropped_ = 0;
  bool first_call_ = true;
};

} // namespace poko::host

#endif
