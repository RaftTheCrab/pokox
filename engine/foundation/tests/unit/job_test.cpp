// ENG-31: dependency-token job system — ordering by dependency, determinism
// under thread reordering, token lifetime, failure isolation, counters.
#include "poko/foundation/job.hpp"

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <thread>
#include <vector>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using poko::job::JobSystem;

// One deterministic chunk of "sim" work: a 64-bit hash chain seeded by index.
// The body writes only its own output slot, which is the contract the header
// states for reproducing results under any interleaving.
std::uint64_t chunk_value(std::uint32_t index) {
  std::uint64_t h = 0x9E3779B97F4A7C15ull ^ (std::uint64_t{index} * 0xBF58476D1CE4E5B9ull);
  for (std::uint32_t step = 0; step < 256; ++step) {
    h ^= h >> 30;
    h *= 0xBF58476D1CE4E5B9ull;
    h ^= h >> 27;
    h *= 0x94D049BB133111EBull;
    h ^= h >> 31;
    h += step;
  }
  return h;
}

// A fixed shape: 64 leaves -> 4 merges of 16 -> 1 final reduce. Each level
// depends only on the level below, so any worker count may interleave the
// independent jobs, but the values handed to the next level are fixed.
struct Simulation {
  static constexpr std::uint32_t kChunks = 64;
  static constexpr std::uint32_t kMergeFanIn = 16;
  static constexpr std::uint32_t kMerges = kChunks / kMergeFanIn;

  std::vector<std::uint64_t> chunk;
  std::vector<std::uint64_t> merged;
  std::uint64_t total = 0;
  std::vector<std::atomic<int>> chunk_done;
  std::vector<std::atomic<int>> merge_visible;  // saw only finished inputs

  Simulation()
      : chunk(kChunks, 0),
        merged(kMerges, 0),
        chunk_done(kChunks),
        merge_visible(kMerges) {
    for (auto& flag : chunk_done) flag.store(0, std::memory_order_relaxed);
    for (auto& flag : merge_visible) flag.store(0, std::memory_order_relaxed);
  }
};

std::vector<std::uint64_t> run_simulation(std::uint32_t workers) {
  Simulation sim;
  JobSystem jobs(workers);

  std::vector<JobSystem::Token> leaves;
  leaves.reserve(Simulation::kChunks);
  for (std::uint32_t i = 0; i < Simulation::kChunks; ++i) {
    leaves.push_back(jobs.submit([&sim, i] {
      sim.chunk[i] = chunk_value(i);
      sim.chunk_done[i].store(1, std::memory_order_release);
    }));
  }

  std::vector<JobSystem::Token> merges;
  merges.reserve(Simulation::kMerges);
  for (std::uint32_t m = 0; m < Simulation::kMerges; ++m) {
    const std::uint32_t first = m * Simulation::kMergeFanIn;
    std::vector<JobSystem::Token> deps(leaves.begin() + first,
                                       leaves.begin() + first + Simulation::kMergeFanIn);
    merges.push_back(jobs.submit(deps, [&sim, m, first] {
      std::uint64_t acc = 0;
      for (std::uint32_t k = 0; k < Simulation::kMergeFanIn; ++k) {
        const std::uint32_t idx = first + k;
        // Every dependency must have published its slot before we read it.
        if (sim.chunk_done[idx].load(std::memory_order_acquire) != 1) {
          sim.merge_visible[m].store(-1, std::memory_order_relaxed);
        }
        acc ^= sim.chunk[idx] + idx;  // order fixed by index, never by run order
      }
      sim.merged[m] = acc;
    }));
  }

  const auto root = jobs.submit(merges, [&sim] {
    std::uint64_t acc = 0;
    for (std::uint32_t m = 0; m < Simulation::kMerges; ++m) {
      if (sim.merge_visible[m].load(std::memory_order_relaxed) != 0) {
        acc = 0xFFFFFFFFFFFFFFFFull;  // poisons the result if a dep was late
      }
      acc ^= sim.merged[m] + m;
    }
    sim.total = acc;
  });
  CHECK(root != JobSystem::kNullToken);
  // Bodies may already have finished while later ones were still being
  // submitted, so pending() is an upper bound here, not the exact total.
  CHECK(jobs.pending() <= Simulation::kChunks + Simulation::kMerges + 1);
  jobs.wait_all();

  CHECK(jobs.pending() == 0);
  CHECK(jobs.completed() == Simulation::kChunks + Simulation::kMerges + 1);
  CHECK(jobs.failures() == 0);
  CHECK(jobs.workers() == workers);
  CHECK(jobs.peak_parallelism() >= 1);
  CHECK(workers == 0 ? jobs.peak_parallelism() == 1 : jobs.peak_parallelism() <= workers);
  for (std::uint32_t m = 0; m < Simulation::kMerges; ++m) {
    CHECK(sim.merge_visible[m].load() == 0);
  }

  std::vector<std::uint64_t> out;
  out.reserve(Simulation::kChunks + Simulation::kMerges + 1);
  out.insert(out.end(), sim.chunk.begin(), sim.chunk.end());
  out.insert(out.end(), sim.merged.begin(), sim.merged.end());
  out.push_back(sim.total);
  return out;
}
}  // namespace

int main() {
  {  // inline mode: same contract without threads
    JobSystem jobs(0);
    CHECK(jobs.workers() == 0);
    int ran = 0;
    const auto a = jobs.submit([&ran] { ran = 1; });
    CHECK(a != JobSystem::kNullToken);
    CHECK(ran == 1);  // inline bodies finish before submit returns
    CHECK(jobs.completed() == 1);
    CHECK(jobs.wait(a));  // a finished token still reports live within the batch
    jobs.wait_all();
    CHECK(!jobs.wait(a));  // retired by wait_all: stale, never re-addressed
  }

  {  // dependency order: each body sees only completed predecessors
    JobSystem jobs(4);
    std::vector<int> order;
    std::atomic<int> stage{0};
    const auto first = jobs.submit([&] {
      CHECK(stage.load() == 0);
      stage.store(1);
      order.push_back(1);
    });
    const auto second = jobs.submit(std::span<const JobSystem::Token>(&first, 1), [&] {
      CHECK(stage.load() == 1);  // dependency effect visible, not just scheduled
      stage.store(2);
      order.push_back(2);
    });
    const auto third = jobs.submit(std::span<const JobSystem::Token>(&second, 1), [&] {
      CHECK(stage.load() == 2);
      order.push_back(3);
    });
    CHECK(third != JobSystem::kNullToken);
    CHECK(jobs.wait(third));
    jobs.wait_all();
    CHECK(order.size() == 3);
    CHECK(order[0] == 1 && order[1] == 2 && order[2] == 3);
  }

  {  // fan-in on two branches, then a join
    JobSystem jobs(4);
    std::atomic<int> left{0}, right{0}, joined{0};
    const auto a = jobs.submit([&] { left.store(1); });
    const auto b = jobs.submit([&] { right.store(1); });
    const JobSystem::Token both[2] = {a, b};
    const auto join = jobs.submit(both, [&] {
      CHECK(left.load() == 1 && right.load() == 1);
      joined.store(1);
    });
    CHECK(join != JobSystem::kNullToken);
    jobs.wait_all();
    CHECK(joined.load() == 1);
    CHECK(jobs.completed() == 3);
  }

  {  // a token may be a dependency of several jobs and waited on repeatedly
    JobSystem jobs(3);
    std::atomic<int> seen{0};
    const auto base = jobs.submit([&] { seen.fetch_add(1); });
    const JobSystem::Token dep[1] = {base};
    const auto one = jobs.submit(dep, [&] { seen.fetch_add(100); });
    const auto two = jobs.submit(dep, [&] { seen.fetch_add(1000); });
    CHECK(one != JobSystem::kNullToken && two != JobSystem::kNullToken);
    CHECK(jobs.wait(base));
    CHECK(jobs.wait(base));  // waits do not consume
    CHECK(jobs.wait(one) && jobs.wait(two));
    jobs.wait_all();
    CHECK(seen.load() == 1101);
  }

  {  // rejections: null, stale and empty bodies submit nothing
    JobSystem jobs(2);
    JobSystem other(1);
    CHECK(!jobs.wait(JobSystem::kNullToken));
    CHECK(!jobs.wait(9999));  // never allocated
    const auto mine = jobs.submit([] {});
    CHECK(mine != JobSystem::kNullToken);
    const JobSystem::Token stale[] = {mine};
    jobs.wait_all();
    CHECK(jobs.submit(stale, [] {}) == JobSystem::kNullToken);
    CHECK(jobs.submit(std::function<void()>{}) == JobSystem::kNullToken);
    const auto stranger = other.submit([] {});  // another system's token
    CHECK(stranger != JobSystem::kNullToken);
    other.wait_all();
    CHECK(jobs.completed() == 1);  // only the one body that was accepted
  }

  {  // a throwing body is counted, never escapes, and dependents still run
    JobSystem jobs(2);
    int dependent_ran = 0;
    const auto bad = jobs.submit([] { throw 7; });
    const JobSystem::Token dep[1] = {bad};
    const auto after = jobs.submit(dep, [&] { dependent_ran = 1; });
    CHECK(after != JobSystem::kNullToken);
    jobs.wait_all();
    CHECK(jobs.failures() == 1);
    CHECK(jobs.completed() == 1);  // completed() counts normal returns only
    CHECK(jobs.completed() + jobs.failures() == 2);  // both jobs finished
    CHECK(dependent_ran == 1);
  }

  {  // determinism: one graph, many worker counts and repeats, bit-identical
    const auto reference = run_simulation(0);
    CHECK(reference.back() != 0xFFFFFFFFFFFFFFFFull);
    const std::uint32_t worker_counts[] = {1, 2, 3, 4, 8, 16};
    for (std::uint32_t workers : worker_counts) {
      for (int repeat = 0; repeat < 5; ++repeat) {
        const auto trial = run_simulation(workers);
        if (trial != reference) {
          std::fprintf(stderr, "FAIL: workers=%u repeat=%d diverged from inline run\n",
                       workers, repeat);
          ++failures;
        }
      }
    }
  }

  {  // many independent jobs: every per-index slot written exactly once
    constexpr std::uint32_t kJobs = 2048;
    std::vector<std::uint64_t> results(kJobs, 0);
    for (int run = 0; run < 3; ++run) {
      std::fill(results.begin(), results.end(), 0);
      JobSystem jobs(8);
      for (std::uint32_t i = 0; i < kJobs; ++i) {
        jobs.submit([&results, i] { results[i] = chunk_value(i); });
      }
      jobs.wait_all();
      CHECK(jobs.completed() == kJobs);
      for (std::uint32_t i = 0; i < kJobs; ++i) CHECK(results[i] == chunk_value(i));
    }
  }

  if (failures) { std::fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
  std::puts("PASS: job system dependency order, token lifetime, failures, determinism");
  return 0;
}
