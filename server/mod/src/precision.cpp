// MOD-09: weekly detector precision, dismiss-reason counts and retune flags.
#include "poko/mod/precision.hpp"

#include <array>
#include <utility>

namespace poko::moderation {

std::string_view name(PrecisionError error) {
  static constexpr std::array<std::string_view, 8> kNames{
      "none",       "empty_detector", "empty_case", "duplicate_case",
      "unknown_case", "invalid_outcome", "already_decided", "empty_reason",
  };
  const auto index = static_cast<std::size_t>(error);
  return index < kNames.size() ? kNames[index] : std::string_view{"unknown"};
}

std::string_view studio_explanation(PrecisionError error) {
  switch (error) {
    case PrecisionError::none:
      return {};
    case PrecisionError::empty_detector:
      return "A flag needs the detector that raised it.";
    case PrecisionError::empty_case:
      return "A flag needs a case.";
    case PrecisionError::duplicate_case:
      return "That case is already tracked.";
    case PrecisionError::unknown_case:
      return "No flagged case has that id.";
    case PrecisionError::invalid_outcome:
      return "A decision is either confirmed or dismissed.";
    case PrecisionError::already_decided:
      return "The case already has an outcome.";
    case PrecisionError::empty_reason:
      return "A dismissal needs a reason code.";
  }
  return {"Unrecognised precision error."};
}

double DetectorCounts::precision() const {
  const std::size_t decided_count = decided();
  if (decided_count == 0) return 1.0;
  return static_cast<double>(confirmed) / static_cast<double>(decided_count);
}

bool DetectorCounts::below_floor() const {
  return decided() >= kMinimumDecisions && precision() < kPrecisionFloor;
}

std::string_view DetectorCounts::suggested_action() const {
  return below_floor() ? "retune" : "keep";
}

PrecisionError PrecisionTracker::flag(std::string_view detector_id,
                                      std::string_view case_id,
                                      std::uint64_t at) {
  if (detector_id.empty()) return PrecisionError::empty_detector;
  if (case_id.empty()) return PrecisionError::empty_case;
  const std::string key(case_id);
  if (cases_.find(key) != cases_.end()) return PrecisionError::duplicate_case;
  Entry entry;
  entry.detector_id = std::string(detector_id);
  entry.flagged_at = at;
  cases_.emplace(key, std::move(entry));
  return PrecisionError::none;
}

PrecisionError PrecisionTracker::decide(std::string_view case_id,
                                        DetectorOutcome outcome,
                                        std::string_view reason_code) {
  const auto found = cases_.find(std::string(case_id));
  if (found == cases_.end()) return PrecisionError::unknown_case;
  Entry& entry = found->second;
  if (entry.outcome != DetectorOutcome::pending) {
    return PrecisionError::already_decided;
  }
  if (outcome == DetectorOutcome::pending) {
    return PrecisionError::invalid_outcome;
  }
  if (outcome == DetectorOutcome::dismissed && reason_code.empty()) {
    return PrecisionError::empty_reason;
  }
  entry.outcome = outcome;
  entry.reason_code = std::string(reason_code);
  return PrecisionError::none;
}

std::vector<DetectorCounts> PrecisionTracker::collect(bool weekly_only,
                                                     std::uint64_t at) const {
  std::map<std::string, DetectorCounts> grouped;
  const std::uint64_t week = at / kPrecisionWeekSeconds;
  for (const auto& pair : cases_) {
    const Entry& entry = pair.second;
    if (weekly_only &&
        entry.flagged_at / kPrecisionWeekSeconds != week) {
      continue;
    }
    DetectorCounts& counts = grouped[entry.detector_id];
    counts.detector_id = entry.detector_id;
    ++counts.opened;
    switch (entry.outcome) {
      case DetectorOutcome::pending:
        ++counts.pending;
        break;
      case DetectorOutcome::confirmed:
        ++counts.confirmed;
        break;
      case DetectorOutcome::dismissed:
        ++counts.dismissed;
        ++counts.dismiss_reasons[entry.reason_code];
        break;
    }
  }
  std::vector<DetectorCounts> rows;
  rows.reserve(grouped.size());
  for (auto& pair : grouped) rows.push_back(std::move(pair.second));
  return rows;
}

std::vector<DetectorCounts> PrecisionTracker::weekly(std::uint64_t at) const {
  return collect(true, at);
}

std::vector<DetectorCounts> PrecisionTracker::all() const {
  return collect(false, 0);
}

}  // namespace poko::moderation
