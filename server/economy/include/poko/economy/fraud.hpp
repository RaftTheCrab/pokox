// ECO-06 (spec 09 "Fraud detection"): identical input hashes across accounts,
// young accounts at the payout cap, shared device fingerprints, 5-sigma
// balance velocity, self-trading and wash trading each open a case in Poko
// Mod. No single signal bans anyone: only a case is created.
#pragma once

#include "poko/mod/case_book.hpp"

#include <cstdint>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>
#include <vector>

namespace poko::economy {

enum class FraudSignal : std::uint8_t {
  identical_input_hash,
  young_max_payout,
  shared_device,
  balance_velocity,
  self_trade,
  wash_trade,
};

[[nodiscard]] inline std::string_view name(FraudSignal signal) {
  switch (signal) {
    case FraudSignal::identical_input_hash: return "identical_input_hash";
    case FraudSignal::young_max_payout: return "young_max_payout";
    case FraudSignal::shared_device: return "shared_device";
    case FraudSignal::balance_velocity: return "balance_velocity";
    case FraudSignal::self_trade: return "self_trade";
    case FraudSignal::wash_trade: return "wash_trade";
  }
  return "unknown";
}

// Thresholds from the spec's signal list; every one is a case, never a ban.
inline constexpr unsigned kIdenticalHashMinAccounts = 2;
inline constexpr std::int64_t kYoungMaxPayoutAmount = 5'000; // daily faucet cap
inline constexpr double kBalanceVelocitySigma = 5.0;
inline constexpr unsigned kWashTradeMinOccurrences = 2;
inline constexpr std::int64_t kWashTradeMinAmount = 100;

struct FraudObservation {
  FraudSignal signal = FraudSignal::wash_trade;
  std::string game_id;
  std::string session_id;
  std::vector<std::string> suspect_ids;
  std::vector<std::string> evidence_cids;
  unsigned occurrences = 0;    // repeated observations in the window
  std::int64_t amount = 0;     // Pokoins moved
  double sigma = 0.0;          // balance velocity, standard deviations
  bool young_accounts = false; // account age under a week
};

[[nodiscard]] inline bool crosses_threshold(FraudObservation const& observation) {
  switch (observation.signal) {
    case FraudSignal::identical_input_hash:
      return observation.occurrences >= kIdenticalHashMinAccounts;
    case FraudSignal::young_max_payout:
      return observation.young_accounts && observation.amount >= kYoungMaxPayoutAmount;
    case FraudSignal::shared_device:
      return observation.occurrences >= 1;
    case FraudSignal::balance_velocity:
      return observation.sigma >= kBalanceVelocitySigma;
    case FraudSignal::self_trade:
      return observation.occurrences >= 1;
    case FraudSignal::wash_trade:
      return observation.occurrences >= kWashTradeMinOccurrences &&
             observation.amount >= kWashTradeMinAmount;
  }
  return false;
}

struct FraudCase {
  bool opened = false;
  std::string case_id;
  FraudSignal signal = FraudSignal::wash_trade;
  std::string reason;
};

// Feeds signals to Poko Mod. One case per (signal, game, suspects) set: a
// repeat of the same signal returns the existing case and opens nothing.
class FraudMonitor {
 public:
  explicit FraudMonitor(moderation::CaseBook& cases) : cases_(cases) {}

  FraudCase report(FraudObservation const& observation, std::uint64_t now) {
    FraudCase result;
    result.signal = observation.signal;

    if (observation.game_id.empty()) {
      result.reason = "missing_game";
      return result;
    }
    if (observation.suspect_ids.empty()) {
      result.reason = "missing_suspects";
      return result;
    }
    const std::string key = dedup_key(observation);
    auto existing = open_.find(key);
    if (existing != open_.end()) {
      result.case_id = existing->second;
      result.reason = "already_open";
      return result;
    }
    if (!crosses_threshold(observation)) {
      result.reason = "below_threshold";
      return result;
    }

    result.case_id = "case-fraud-" + std::to_string(++sequence_);
    std::vector<std::string> reports;
    reports.reserve(observation.suspect_ids.size());
    for (std::string const& suspect : observation.suspect_ids) {
      reports.push_back("fraud:" + std::string(name(observation.signal)) + ":" + suspect);
    }
    const moderation::CaseError error =
        cases_.open_case(result.case_id, std::move(reports), observation.game_id, now);
    if (error != moderation::CaseError::none) {
      result.case_id.clear();
      result.reason = "case_rejected";
      return result;
    }
    open_.emplace(key, result.case_id);
    result.opened = true;
    result.reason = "opened";
    return result;
  }

  [[nodiscard]] std::string_view case_for(FraudObservation const& observation) const {
    auto existing = open_.find(dedup_key(observation));
    return existing == open_.end() ? std::string_view{} : std::string_view{existing->second};
  }

 private:
  static std::string dedup_key(FraudObservation const& observation) {
    std::string key(name(observation.signal));
    key += '|';
    key += observation.game_id;
    for (std::string const& suspect : observation.suspect_ids) {
      key += '|';
      key += suspect;
    }
    return key;
  }

  moderation::CaseBook& cases_;
  std::unordered_map<std::string, std::string> open_;
  std::uint64_t sequence_ = 0;
};

}  // namespace poko::economy
