#include "poko/client/patcher.hpp"

#include <cstdlib>
#include <iostream>
#include <map>
#include <string>
#include <string_view>
#include <vector>

using namespace poko::client;

namespace {
void check(bool value, std::string_view message) {
  if (!value) {
    std::cerr << "CLI-04 failed: " << message << '\n';
    std::exit(1);
  }
}

// Deterministic xorshift so interruption points replay identically.
struct Rng {
  std::uint64_t s = 0x9E3779B97F4A7C15ull;
  std::uint64_t next() {
    s ^= s << 13; s ^= s >> 7; s ^= s << 17;
    return s;
  }
};

std::vector<std::uint8_t> chunk_bytes(int i, std::size_t n) {
  std::vector<std::uint8_t> out(n);
  for (std::size_t k = 0; k < n; ++k) out[k] = static_cast<std::uint8_t>((k * 7u + i * 13u + 3u) & 0xFFu);
  return out;
}
}  // namespace

int main() {
  // Build 40 real chunks with real CIDs.
  std::map<std::string, std::vector<std::uint8_t>> store;
  std::vector<std::string> desired;
  for (int i = 0; i < 40; ++i) {
    auto bytes = chunk_bytes(i, 256 + static_cast<std::size_t>(i) * 3);
    std::string cid = patcher_detail::sha256_hex(bytes);
    desired.push_back(cid);
    store.emplace(cid, std::move(bytes));
  }
  // Ten of them are already cached; one stale cached chunk should be removed.
  std::vector<std::string> cached(desired.begin(), desired.begin() + 10);
  const std::string stale = patcher_detail::sha256_hex(chunk_bytes(999, 50));
  cached.push_back(stale);

  // Step 2: diff.
  const PatchDiff diff = diff_chunks(desired, cached);
  check(diff.add.size() == 30, "add set wrong");
  check(diff.keep.size() == 10, "keep set wrong");
  check(diff.remove.size() == 1 && diff.remove[0] == stale, "remove set wrong");

  // Straight run: four connections, verify, swap. Keep its final set as the
  // reference for the interrupted run below.
  std::set<std::string> reference;
  {
    PatchSession s(desired, cached);
    check(s.pending_count() == 30, "pending wrong at start");
    check(s.swap() == PatchError::incomplete, "swap allowed before completion");
    auto batch = s.next_downloads();
    check(batch.size() == kPatcherConnections, "batch not four connections");
    check(s.next_downloads().empty(), "more than four in flight");
    // A corrupted download is refused and stays pending.
    auto bad = store[batch[0]];
    bad[5] ^= 0x01;
    check(s.complete(batch[0], bad) == PatchError::hash_mismatch, "corrupt chunk accepted");
    check(!s.verified().count(batch[0]), "corrupt chunk staged");
    check(s.redownloads() == 1, "redownload not counted");
    // Completing something never issued is refused.
    check(s.complete(desired[0], store[desired[0]]) == PatchError::not_in_flight, "unissued completion accepted");
    // Complete the remaining three connections from the initial batch.
    for (std::size_t i = 1; i < batch.size(); ++i) {
      check(s.complete(batch[i], store[batch[i]]) == PatchError::none, "good chunk refused");
    }
    // Finish everything.
    while (!s.complete_set()) {
      for (const auto& cid : s.next_downloads()) {
        check(s.complete(cid, store[cid]) == PatchError::none, "good chunk refused");
      }
    }
    check(s.swap() == PatchError::none, "swap refused when complete");
    check(s.swap() == PatchError::already_swapped, "double swap allowed");
    check(s.verified().size() == 40, "verified set not full");
    reference = s.verified();
  }

  // Acceptance: one session survives exactly 1,000 interruptions and reaches
  // the same verified set as the straight run. Completing one real chunk every
  // 40 interruptions exercises progress persistence while deliberately
  // keeping work pending for the entire interruption campaign. This avoids
  // turning a state-machine acceptance test into 35,000+ instrumented SHA-256
  // computations under MSVC ASan.
  PatchSession resumed(desired, cached);
  Rng rng;
  std::size_t interruptions = 0;
  for (std::size_t cycle = 0; cycle < 1000; ++cycle) {
    auto batch = resumed.next_downloads();
    check(!batch.empty(), "session completed before 1,000 interruptions");

    if ((cycle + 1) % 40 == 0) {
      const std::size_t index = static_cast<std::size_t>(rng.next() % batch.size());
      const std::string cid = batch[index];
      check(resumed.complete(cid, store[cid]) == PatchError::none,
            "good chunk refused before interruption");
    }

    resumed.interrupt();
    ++interruptions;
  }
  check(interruptions == 1000, "did not execute exactly 1,000 interruptions");
  check(!resumed.complete_set(), "session had no work left after interruption campaign");

  while (!resumed.complete_set()) {
    for (const auto& cid : resumed.next_downloads()) {
      check(resumed.complete(cid, store[cid]) == PatchError::none,
            "good chunk refused after resume");
    }
  }
  check(resumed.swap() == PatchError::none, "swap refused after resume");
  check(resumed.verified() == reference, "final set differed after 1,000 interruptions");
  check(resumed.verified().size() == 40, "final set not the full manifest");

  check(std::string(patch_error_name(PatchError::hash_mismatch)) == "hash_mismatch", "error name wrong");

  std::cout << "CLI-04 patcher: 1,000 interruptions produced an identical verified set\n";
}
