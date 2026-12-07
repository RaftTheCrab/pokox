#include "poko/foundation/job.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace poko::job {
namespace {

constexpr std::uint32_t kMaxWorkers = 64;
constexpr std::uint32_t kMaxSlots = 0xFFFF;  // index fits the token's low half
constexpr std::uint64_t kIndexMask = 0xFFFFull;
constexpr std::uint32_t kGenerationShift = 16;

struct Slot {
  enum class State : std::uint8_t { free, queued, running, done };
  std::uint32_t generation = 0;
  State state = State::free;
  std::uint32_t deps = 0;
  std::function<void()> body;
  std::vector<JobSystem::Token> dependents;
};

JobSystem::Token encode(std::uint32_t generation, std::uint32_t index) {
  return (static_cast<JobSystem::Token>(generation) << kGenerationShift) |
         static_cast<JobSystem::Token>(index);
}

}  // namespace

struct JobSystem::Impl {
  explicit Impl(std::uint32_t worker_count) : workers(worker_count) {}

  mutable std::mutex mutex;
  std::condition_variable work_available;
  std::condition_variable progress;
  // A deque, not a vector: submit() may be called from a worker, and a worker
  // holds a Slot* across the unlocked body. Deque growth never moves existing
  // slots, so that pointer stays valid; a vector's growth would free it.
  std::deque<Slot> slots;
  std::deque<Token> ready;
  std::vector<std::thread> threads;
  std::uint32_t workers = 0;
  std::uint32_t outstanding = 0;
  std::uint32_t running = 0;
  std::uint32_t peak = 0;
  std::uint64_t completed_ok = 0;
  std::uint64_t failed = 0;
  bool stopping = false;

  // Null for a null, stale or retired token. Caller holds the mutex.
  Slot* live(Token token) {
    const std::uint32_t index =
        static_cast<std::uint32_t>(token & kIndexMask);
    if (index == 0 || index > slots.size()) return nullptr;
    Slot& slot = slots[index - 1];
    const std::uint32_t generation =
        static_cast<std::uint32_t>(token >> kGenerationShift);
    if (slot.generation != generation) return nullptr;
    if (slot.state == Slot::State::free) return nullptr;
    return &slot;
  }

  // Allocates a slot for one submission; the caller holds the mutex.
  Slot* allocate(Token& token) {
    for (std::size_t i = 0; i < slots.size(); ++i) {
      if (slots[i].state == Slot::State::free) {
        Slot& slot = slots[i];
        slot.body = nullptr;
        slot.deps = 0;
        slot.dependents.clear();
        token = encode(slot.generation, static_cast<std::uint32_t>(i) + 1);
        return &slot;
      }
    }
    if (slots.size() >= kMaxSlots) return nullptr;
    slots.emplace_back();
    token = encode(0, static_cast<std::uint32_t>(slots.size()));
    return &slots.back();
  }

  void retire_done() {
    for (Slot& slot : slots) {
      if (slot.state != Slot::State::done) continue;
      slot.state = Slot::State::free;
      slot.body = nullptr;
      slot.deps = 0;
      slot.dependents.clear();
      ++slot.generation;  // unsigned wrap is defined after 2^32 retirements
    }
    ready.clear();
  }

  void worker_loop() {
    std::unique_lock lock(mutex);
    for (;;) {
      work_available.wait(lock, [this] { return stopping || !ready.empty(); });
      if (ready.empty()) break;  // stopping and drained
      const Token token = ready.front();
      ready.pop_front();
      Slot* slot = live(token);
      if (slot == nullptr) continue;
      slot->state = Slot::State::running;
      ++running;
      if (running > peak) peak = running;
      std::function<void()> body = std::move(slot->body);
      lock.unlock();

      bool ok = true;
      try {
        body();
      } catch (...) {
        ok = false;
      }

      lock.lock();
      slot->state = Slot::State::done;
      slot->body = nullptr;
      --running;
      if (ok) {
        ++completed_ok;
      } else {
        ++failed;
      }
      for (Token dependent : slot->dependents) {
        Slot* target = live(dependent);
        if (target == nullptr) continue;
        if (--target->deps == 0) {
          ready.push_back(dependent);
          work_available.notify_one();
        }
      }
      slot->dependents.clear();
      --outstanding;
      progress.notify_all();
    }
  }
};

JobSystem::JobSystem(std::uint32_t workers)
    : impl_(new Impl(workers > kMaxWorkers ? kMaxWorkers : workers)) {
  if (impl_->workers == 0) return;
  impl_->threads.reserve(impl_->workers);
  try {
    for (std::uint32_t i = 0; i < impl_->workers; ++i)
      impl_->threads.emplace_back([this] { impl_->worker_loop(); });
  } catch (...) {
    // A thread that failed to start must not leak the ones already running:
    // a throwing constructor skips ~JobSystem(), which would join them.
    {
      std::lock_guard lock(impl_->mutex);
      impl_->stopping = true;
    }
    impl_->work_available.notify_all();
    for (std::thread& thread : impl_->threads) thread.join();
    delete impl_;
    impl_ = nullptr;
    throw;
  }
}

JobSystem::~JobSystem() {
  wait_all();
  {
    std::lock_guard lock(impl_->mutex);
    impl_->stopping = true;
  }
  impl_->work_available.notify_all();
  for (std::thread& thread : impl_->threads) thread.join();
  delete impl_;
}

JobSystem::Token JobSystem::submit(std::span<const Token> dependencies,
                                   std::function<void()> body) {
  if (!body) return kNullToken;
  std::unique_lock lock(impl_->mutex);
  for (Token dependency : dependencies) {
    if (impl_->live(dependency) == nullptr) return kNullToken;
  }
  Token token = kNullToken;
  Slot* slot = impl_->allocate(token);
  if (slot == nullptr) return kNullToken;
  slot->body = std::move(body);
  slot->deps = 0;
  for (Token dependency : dependencies) {
    Slot* source = impl_->live(dependency);
    if (source->state != Slot::State::done) ++slot->deps;
    source->dependents.push_back(token);
  }
  ++impl_->outstanding;
  if (impl_->workers == 0) {
    // Inline executor: dependencies were already satisfied when they returned,
    // so the body simply runs here before submit() returns.
    slot->state = Slot::State::running;
    ++impl_->running;
    if (impl_->running > impl_->peak) impl_->peak = impl_->running;
    std::function<void()> run = std::move(slot->body);
    lock.unlock();
    bool ok = true;
    try {
      run();
    } catch (...) {
      ok = false;
    }
    lock.lock();
    slot->state = Slot::State::done;
    slot->body = nullptr;
    --impl_->running;
    if (ok) {
      ++impl_->completed_ok;
    } else {
      ++impl_->failed;
    }
    // Release dependents exactly as the worker path does; dropping them here
    // would leave their dep counts permanently above zero.
    for (Token dependent : slot->dependents) {
      Slot* target = impl_->live(dependent);
      if (target == nullptr) continue;
      if (--target->deps == 0) impl_->ready.push_back(dependent);
    }
    slot->dependents.clear();
    --impl_->outstanding;
    impl_->progress.notify_all();
    return token;
  }
  slot->state = Slot::State::queued;
  if (slot->deps == 0) {
    impl_->ready.push_back(token);
    impl_->work_available.notify_one();
  }
  return token;
}

JobSystem::Token JobSystem::submit(std::function<void()> body) {
  return submit(std::span<const Token>{}, std::move(body));
}

bool JobSystem::wait(Token token) {
  std::unique_lock lock(impl_->mutex);
  Slot* slot = impl_->live(token);
  if (slot == nullptr) return false;
  while (slot->state != Slot::State::done) {
    impl_->progress.wait(lock);
    slot = impl_->live(token);
    if (slot == nullptr) return false;
  }
  return true;
}

void JobSystem::wait_all() {
  std::unique_lock lock(impl_->mutex);
  impl_->progress.wait(lock, [this] { return impl_->outstanding == 0; });
  impl_->retire_done();
}

std::uint32_t JobSystem::pending() const {
  std::lock_guard lock(impl_->mutex);
  return impl_->outstanding;
}

std::uint32_t JobSystem::workers() const { return impl_->workers; }

std::uint32_t JobSystem::peak_parallelism() const {
  std::lock_guard lock(impl_->mutex);
  return impl_->peak;
}

std::uint64_t JobSystem::completed() const {
  std::lock_guard lock(impl_->mutex);
  return impl_->completed_ok;
}

std::uint64_t JobSystem::failures() const {
  std::lock_guard lock(impl_->mutex);
  return impl_->failed;
}

}  // namespace poko::job
