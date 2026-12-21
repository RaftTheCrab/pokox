// P6 D1: the rate limiter the host's hot-path log lines obey. Flooded, it
// emits exactly the budget's worth of lines per interval, counts every drop,
// and summarizes the drop count once when the interval rolls — the shape the
// host_log_e2e then proves end to end against a real host process.
#include "poko/host/host_stats.hpp"

#include <iostream>

namespace {

int errors = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    ++errors;
    std::cerr << "FAIL: " << what << "\n";
  }
}

void test_budget_holds_under_flood() {
  poko::host::RateLimitedLog log(5, 1000);
  std::uint32_t emitted = 0;
  for (int i = 0; i < 100; ++i)
    if (log.allow(500).emit) ++emitted; // all inside one interval
  check(emitted == 5, "a flood emits at most the budget's worth of lines");
  check(log.overflow() == 95, "every dropped line is counted as overflow");
}

void test_summary_once_on_interval_roll() {
  poko::host::RateLimitedLog log(2, 1000);
  (void)log.allow(0);
  (void)log.allow(10);
  for (int i = 0; i < 10; ++i) (void)log.allow(20); // 10 drops over the interval
  check(log.overflow() == 10, "drops are counted as they happen");
  const auto d = log.allow(1100);                   // the interval rolled
  check(d.emit && d.summary && d.dropped == 10,
        "the first call of a new interval returns the drop summary once");
  check(log.overflow() == 10, "the total stays put — the summary spent, not the count");
  const auto next = log.allow(1150);
  check(next.emit && !next.summary, "the event after the summary renders normally");
}

void test_idle_flush_after_flood_ends() {
  poko::host::RateLimitedLog log(2, 1000);
  for (int i = 0; i < 10; ++i) (void)log.allow(100); // budget + 8 drops, flood over
  check(!log.take_pending_summary(500).emit, "no summary while the interval is still open");
  const auto d = log.take_pending_summary(1100);
  check(d.emit && d.summary && d.dropped == 8, "an idle loop flushes the drop summary on the roll");
  check(!log.take_pending_summary(1200).emit, "the summary is flushed exactly once");
}

void test_fresh_budget_each_interval() {
  poko::host::RateLimitedLog log(3, 500);
  for (int i = 0; i < 5; ++i) (void)log.allow(100); // budget + 2 drops
  const auto d = log.allow(700);                    // new interval opens with the pending summary
  check(d.emit && d.summary && d.dropped == 2, "the rolled interval summarizes its two drops");
  std::uint32_t emitted = 0;
  for (int i = 0; i < 3; ++i) {
    const auto line = log.allow(710 + static_cast<std::uint64_t>(i) * 10);
    check(line.emit && !line.summary, "post-summary lines render the event itself");
    if (line.emit && !line.summary) ++emitted;
  }
  check(emitted == 3, "the new interval still has its full budget after the summary");
}

void test_zero_interval_is_safe() {
  poko::host::RateLimitedLog log(2, 0); // degenerate config must not divide by zero
  check(log.allow(0).emit, "zero interval still emits within budget");
}

} // namespace

int main() {
  test_budget_holds_under_flood();
  test_summary_once_on_interval_roll();
  test_idle_flush_after_flood_ends();
  test_fresh_budget_each_interval();
  test_zero_interval_is_safe();
  if (errors == 0) std::cout << "rate_limited_log_test: all checks passed\n";
  return errors == 0 ? 0 : 1;
}
