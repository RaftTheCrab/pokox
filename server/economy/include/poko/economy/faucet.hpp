// ECO-03 (spec 09): the play-payout faucet pays only for proven activity.
// Authority issues a 16-byte challenge every 30 s; the client answers within
// 20 s with hashed movement deltas, chat, UI clicks, menu and purchase input,
// each with timestamps. The answer is scored on distinct kinds, timing
// variance and displacement; a 2-minute bucket pays 5 Pokoins only when at
// least 3 of its 4 challenges pass. FIX-02: clicker (varied) games never earn
// on raw click counts — clicks alone are capped at one kind and need the
// server-side sequence counter (F8).
#pragma once

#include "poko/economy/ledger.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>

namespace poko::economy {

inline constexpr std::uint64_t kFaucetChallengeIntervalMs = 30'000;
inline constexpr std::uint64_t kFaucetResponseWindowMs = 20'000;
inline constexpr std::uint64_t kFaucetBucketMs = 120'000;
inline constexpr std::uint32_t kFaucetChallengesPerBucket = 4;
inline constexpr std::uint32_t kFaucetPassesForPayout = 3;
inline constexpr std::int64_t kFaucetBucketPayout = 5;
inline constexpr std::int64_t kFaucetDailyCap = 5'000;
inline constexpr std::uint32_t kActivityMinKinds = 3;
inline constexpr std::uint32_t kActivityMinTimingVarianceMs = 10;

enum class InputKind : std::uint8_t { movement, chat, ui_click, menu, purchase };
inline constexpr std::uint32_t kInputKindCount = 5;

enum class FaucetMode : std::uint8_t { standard, varied };

enum class ResponseError : std::uint8_t {
  none,
  unknown_challenge,
  expired,
  replayed,
  unproven,
};

[[nodiscard]] inline std::string_view name(ResponseError error) {
  switch (error) {
    case ResponseError::none: return "none";
    case ResponseError::unknown_challenge: return "unknown_challenge";
    case ResponseError::expired: return "expired";
    case ResponseError::replayed: return "replayed";
    case ResponseError::unproven: return "unproven";
  }
  return "unknown";
}

struct Challenge {
  std::uint64_t id = 0;
  std::array<std::uint8_t, 16> nonce{};
  std::uint64_t bucket = 0;    // 2-minute index
  std::uint64_t issued_at = 0; // milliseconds
};

// One client answer. `kinds` is a bitmask of InputKind bits actually observed
// in the window; `click_count` is the raw count and never proof by itself.
struct ActivityResponse {
  std::uint32_t kinds = 0;
  std::uint32_t click_count = 0;
  std::uint64_t click_seq = 0; // server-issued monotonic sequence (F8)
  std::uint32_t timing_variance_ms = 0;
  double displacement = 0.0; // movement distance observed in the window
};

struct Verdict {
  ResponseError error = ResponseError::none;
  std::uint32_t distinct_kinds = 0;
  std::uint32_t score = 0;
  bool counted = false; // passed and credited to its bucket
};

// The payout_bucket row: per 2-minute bucket, the score and the challenge ids
// that were scored (spec 09 step 4).
struct PayoutBucketRecord {
  std::string session_id;
  std::uint64_t bucket = 0;
  std::uint32_t challenges = 0;
  std::uint32_t passes = 0;
  std::uint32_t best_score = 0;
  std::array<std::uint64_t, kFaucetChallengesPerBucket> challenge_ids{};
  bool paid = false;
};

class Faucet {
 public:
  Faucet(std::string session_id, std::string developer_id, FaucetMode mode,
         std::uint64_t nonce_seed = 0)
      : session_id_(std::move(session_id)),
        developer_id_(std::move(developer_id)),
        mode_(mode),
        seed_(nonce_seed) {}

  // Issues the challenge for `now`'s 30-second window; repeat calls inside the
  // same window return the same challenge. Returns null at the bucket's four
  // challenge ceiling.
  Challenge const* issue(std::uint64_t now_ms) {
    const std::uint64_t slot = now_ms / kFaucetChallengeIntervalMs;
    if (has_slot_ && slot == slot_) {
      auto it = open_.find(slot_id_);
      return it == open_.end() ? nullptr : &it->second;
    }
    slot_ = slot;
    has_slot_ = true;

    Challenge challenge;
    challenge.id = next_id_++;
    challenge.bucket = now_ms / kFaucetBucketMs;
    challenge.issued_at = now_ms;
    std::uint64_t r = splitmix(seed_ ^ (challenge.id * 0x9E3779B97F4A7C15ull) ^ now_ms);
    for (std::size_t i = 0; i < challenge.nonce.size(); ++i) {
      challenge.nonce[i] = static_cast<std::uint8_t>(r >> ((i % 8) * 8));
      if (i % 8 == 7) r = splitmix(r);
    }

    PayoutBucketRecord& bucket = buckets_[challenge.bucket];
    bucket.session_id = session_id_;
    bucket.bucket = challenge.bucket;
    if (bucket.challenges >= kFaucetChallengesPerBucket) {
      has_slot_ = false; // window refused; nothing open for this slot
      return nullptr;
    }
    bucket.challenge_ids[bucket.challenges++] = challenge.id;

    slot_id_ = challenge.id;
    auto [it, inserted] = open_.emplace(challenge.id, challenge);
    (void)inserted;
    return &it->second;
  }

  // Scores one answer. Expired, replayed and unknown challenges are refused
  // without crediting the bucket.
  Verdict respond(std::uint64_t challenge_id, std::uint64_t now_ms,
                  ActivityResponse const& response) {
    Verdict verdict;
    auto it = open_.find(challenge_id);
    if (it == open_.end()) {
      verdict.error = ResponseError::unknown_challenge;
      return verdict;
    }
    Challenge const& challenge = it->second;
    if (answered_.count(challenge_id) != 0) {
      verdict.error = ResponseError::replayed;
      return verdict;
    }
    if (now_ms > challenge.issued_at + kFaucetResponseWindowMs) {
      verdict.error = ResponseError::expired;
      return verdict;
    }
    answered_.insert(challenge_id);

    std::uint32_t kinds = response.kinds & ((1u << kInputKindCount) - 1u);
    const std::uint32_t click_bit = 1u << static_cast<std::uint32_t>(InputKind::ui_click);
    // Clicks are Validated, never Trusted (F8): a click kind needs a fresh
    // server-issued sequence counter, and raw click counts add nothing.
    if ((kinds & click_bit) != 0 &&
        (response.click_seq == 0 || response.click_seq <= last_click_seq_)) {
      kinds &= ~click_bit;
    }

    const std::uint32_t non_click = kinds & ~click_bit;
    verdict.distinct_kinds = std::popcount(kinds);
    verdict.score = static_cast<std::uint32_t>(
        250 * verdict.distinct_kinds + (response.displacement > 0.0 ? 150 : 0) +
        std::min<std::uint32_t>(response.timing_variance_ms, 100));

    const bool varied_ok =
        mode_ == FaucetMode::standard || std::popcount(non_click) >= 2;
    verdict.counted = verdict.distinct_kinds >= kActivityMinKinds &&
                      response.displacement > 0.0 &&
                      response.timing_variance_ms >= kActivityMinTimingVarianceMs &&
                      varied_ok;
    if (!verdict.counted) verdict.error = ResponseError::unproven;

    PayoutBucketRecord& bucket = buckets_[challenge.bucket];
    bucket.best_score = std::max(bucket.best_score, verdict.score);
    if (verdict.counted) {
      ++bucket.passes;
      if (response.click_seq > last_click_seq_) last_click_seq_ = response.click_seq;
    }
    return verdict;
  }

  [[nodiscard]] PayoutBucketRecord const* record(std::uint64_t bucket) const {
    auto it = buckets_.find(bucket);
    return it == buckets_.end() ? nullptr : &it->second;
  }

  // Credits the bucket's payout once, when at least 3 of its 4 challenges
  // passed and the daily 5,000 cap allows it. The caller posts the transaction.
  std::optional<Transaction> claim(std::uint64_t bucket, std::uint64_t now_ms) {
    auto it = buckets_.find(bucket);
    if (it == buckets_.end()) return std::nullopt;
    PayoutBucketRecord& record = it->second;
    if (record.paid || record.challenges < kFaucetChallengesPerBucket ||
        record.passes < kFaucetPassesForPayout) {
      return std::nullopt;
    }
    const std::uint64_t day = now_ms / 86'400'000;
    if (paid_today_[day] + kFaucetBucketPayout > kFaucetDailyCap) return std::nullopt;
    record.paid = true;
    paid_today_[day] += kFaucetBucketPayout;
    const std::string bucket_key = "b" + std::to_string(bucket);
    return make_play_payout(developer_id_, kFaucetBucketPayout, session_id_,
                            bucket_key, now_ms);
  }

  [[nodiscard]] FaucetMode mode() const { return mode_; }

 private:
  static std::uint64_t splitmix(std::uint64_t z) {
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
  }

  std::string session_id_;
  std::string developer_id_;
  FaucetMode mode_;
  std::uint64_t seed_;
  std::uint64_t next_id_ = 1;
  std::uint64_t slot_ = 0;
  std::uint64_t slot_id_ = 0;
  bool has_slot_ = false;
  std::uint64_t last_click_seq_ = 0;
  std::unordered_map<std::uint64_t, Challenge> open_;
  std::unordered_set<std::uint64_t> answered_;
  std::unordered_map<std::uint64_t, PayoutBucketRecord> buckets_;
  std::unordered_map<std::uint64_t, std::int64_t> paid_today_;
};

}  // namespace poko::economy
