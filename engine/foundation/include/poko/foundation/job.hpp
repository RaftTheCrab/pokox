#pragma once

#include <cstdint>
#include <functional>
#include <span>

namespace poko::job {

// ENG-31: dependency-token job system. Work is submitted as a body plus the
// tokens it must run after; a token is the unit a caller waits on or passes as
// a dependency. Dependencies, not submission time, decide what may run, so a
// body only ever observes the completed effects of the tokens it named.
//
// Determinism contract: for one dependency graph, a job's body sees exactly
// its transitive dependencies' effects no matter how many workers run or in
// what order independent jobs interleave. Results are therefore identical
// under thread reordering as long as bodies write results keyed by their own
// job (their slot in an output array), which is the same rule engines apply to
// parallel ECS chunks. Two independent bodies that both write one shared cell
// are unordered by contract and may differ between runs.
//
// Token lifetime: a token is live from submit() until retire-then-recycle in
// wait_all(). Waiting does not consume a token, so one token may be a
// dependency of several later jobs and may be waited on repeatedly. wait_all()
// blocks until every outstanding job completed and then retires the finished
// slots, which invalidates their tokens; the next submit() reuses those slots
// with a new generation. A stale token handed to wait() reports false and one
// handed to submit() as a dependency yields a null token. The token stores a
// 32-bit generation and 16-bit slot index; aliasing therefore requires 2^32
// retirements of the same slot instead of the old 2^16 bound.
//
// Sizing: the system is created with an explicit worker count. 0 runs bodies
// inline on the submitting thread in submission order (a single-threaded
// executor with the same contract), which lets tests and replay run the same
// graph without threads. A non-zero count caps at 64 workers.
//
// Threads: submit(), wait() and wait_all() are meant for one owning thread.
// submit() may be called from a worker, but wait() from a worker that waits on
// a job which in turn needs that worker deadlocks; a body must never block on
// unfinished work.
//
// Failures: a body that throws is recorded (failures() counts it) and its job
// is treated as complete so dependents still run; the exception never escapes
// the worker thread, because that would terminate the process.
class JobSystem {
 public:
  using Token = std::uint64_t;

  // Null token: what submit() returns for an invalid dependency, and never a
  // valid handle.
  static constexpr Token kNullToken = 0;

  explicit JobSystem(std::uint32_t workers);
  ~JobSystem();

  JobSystem(const JobSystem&) = delete;
  JobSystem& operator=(const JobSystem&) = delete;

  // Submits body to run after every token in dependencies completed. Each
  // dependency must be a live token of this system or a token this system
  // already completed; a null or stale token returns kNullToken and nothing is
  // submitted. Tokens are not portable: a token from another JobSystem is
  // detected only if its bits happen to be dead here, so never pass one.
  // The dequeued order among ready jobs is submission order, but only
  // dependencies order effects.
  Token submit(std::span<const Token> dependencies, std::function<void()> body);
  Token submit(std::function<void()> body);

  // Blocks until the job named by token completed and reports whether the
  // token was live. A token completed earlier also reports true. Waits do not
  // consume the token.
  bool wait(Token token);

  // Blocks until every outstanding job completed, then retires the finished
  // slots (invalidating their tokens) so memory stays bounded per batch.
  void wait_all();

  // Jobs submitted and not yet completed.
  std::uint32_t pending() const;
  // Worker count this system was built with (0 = inline).
  std::uint32_t workers() const;
  // Highest number of bodies that ever ran at the same time; 1 in inline mode.
  // A scheduling observation, never an input to results.
  std::uint32_t peak_parallelism() const;
  // Bodies that returned normally; a throwing body is counted by failures()
  // instead, so completed() + failures() is every body that finished.
  std::uint64_t completed() const;
  std::uint64_t failures() const;

 private:
  struct Impl;
  Impl* impl_;
};

}  // namespace poko::job
