// SIM-07 acceptance: three golden scenarios replay byte-identically, conserve
// every ledger row, keep R clamped and move in their declared direction.
#include "poko/economy/sim/goldens.hpp"

#include <cstdlib>
#include <iostream>
#include <string_view>

namespace {

void check(bool condition, std::string_view message) {
  if (!condition) {
    std::cerr << "SIM-07 acceptance failed: " << message << '\n';
    std::exit(1);
  }
}

}  // namespace

int main() {
  using namespace poko::economy::sim;

  const GoldenRun baseline = run_golden(kGoldenScenarios[0]);
  check(baseline.invariant_pass, "baseline invariants pass");
  check(baseline.replay_exact, "baseline snapshot replays byte-identically");
  check(!baseline.snapshot.empty(), "baseline emits a snapshot");
  check(golden_direction_passes(GoldenKind::baseline, baseline.metrics,
                                baseline.metrics),
        "baseline has an active economy");

  for (std::size_t index = 1; index < kGoldenScenarios.size(); ++index) {
    const GoldenScenario& golden = kGoldenScenarios[index];
    const GoldenRun run = run_golden(golden);
    check(run.invariant_pass, "stress golden invariants pass");
    check(run.replay_exact, "stress golden replays byte-identically");
    check(run.snapshot != baseline.snapshot,
          "stress golden differs from the neutral baseline");
    check(golden_direction_passes(golden.kind, baseline.metrics, run.metrics),
          "stress golden moves in its declared direction");
  }

  // A seed change must change the canonical output, proving the golden includes
  // RNG behaviour rather than only static scenario metadata.
  Scenario changed_seed = baseline.scenario;
  ++changed_seed.seed;
  check(canonical_snapshot(run_scenario(changed_seed)) != baseline.snapshot,
        "a seed change changes the golden snapshot");

  std::cout << "SIM-07 three golden scenarios passed\n";
  return 0;
}
