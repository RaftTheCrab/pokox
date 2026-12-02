// MOD-09: detector precision tracking (spec 10). Every detector opens cases;
// weekly precision is confirmed over decided cases, dismiss reasons are logged
// per detector, and a detector mostly dismissed at the minimum sample size is
// flagged for retuning or removal.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace poko::moderation {

inline constexpr std::uint64_t kPrecisionWeekSeconds = 7 * 24 * 60 * 60;
inline constexpr std::size_t kMinimumDecisions = 10;
inline constexpr double kPrecisionFloor = 0.5;

enum class DetectorOutcome : std::uint8_t { pending, confirmed, dismissed };

enum class PrecisionError : std::uint8_t {
  none,
  empty_detector,
  empty_case,
  duplicate_case,
  unknown_case,
  invalid_outcome,
  already_decided,
  empty_reason,
};

std::string_view name(PrecisionError error);
std::string_view studio_explanation(PrecisionError error);

struct DetectorCounts {
  std::string detector_id;
  std::size_t opened = 0;
  std::size_t confirmed = 0;
  std::size_t dismissed = 0;
  std::size_t pending = 0;
  std::map<std::string, std::size_t> dismiss_reasons;

  [[nodiscard]] std::size_t decided() const { return confirmed + dismissed; }
  [[nodiscard]] double precision() const;
  [[nodiscard]] bool below_floor() const;
  [[nodiscard]] std::string_view suggested_action() const;
};

class PrecisionTracker {
 public:
  PrecisionError flag(std::string_view detector_id, std::string_view case_id,
                      std::uint64_t at);
  PrecisionError decide(std::string_view case_id, DetectorOutcome outcome,
                        std::string_view reason_code);

  // Rows for cases flagged in the week containing `at`.
  [[nodiscard]] std::vector<DetectorCounts> weekly(std::uint64_t at) const;
  [[nodiscard]] std::vector<DetectorCounts> all() const;

 private:
  struct Entry {
    std::string detector_id;
    std::uint64_t flagged_at = 0;
    DetectorOutcome outcome = DetectorOutcome::pending;
    std::string reason_code;
  };

  [[nodiscard]] std::vector<DetectorCounts> collect(bool weekly_only,
                                                    std::uint64_t at) const;

  std::unordered_map<std::string, Entry> cases_;
};

}  // namespace poko::moderation
