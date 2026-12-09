// SIM-02: deterministic economy scenario parsing and seeded random stream.
// Scenarios are UTF-8 text with one key=value pair per line. This keeps the
// boundary dependency-free; Studio can convert CBOR into this canonical form.
// SIM-06 adds repeatable `event=` lines for scheduled shocks.
#pragma once

#include "poko/economy/ledger.hpp"
#include "poko/economy/sim/shocks.hpp"

#include <array>
#include <charconv>
#include <cstdint>
#include <limits>
#include <string>
#include <string_view>
#include <vector>

namespace poko::economy::sim {

struct AgentCounts {
  std::uint32_t casual = 1000;
  std::uint32_t active = 200;
  std::uint32_t developer = 30;
  std::uint32_t trader = 40;
  std::uint32_t farmer = 15;
  std::uint32_t whale = 3;
  std::uint32_t sinker = 25;

  [[nodiscard]] std::uint64_t total() const {
    return static_cast<std::uint64_t>(casual) + active + developer + trader +
           farmer + whale + sinker;
  }
  bool operator==(const AgentCounts&) const = default;
};

struct Scenario {
  std::uint32_t version = 1;
  std::uint64_t seed = 0xC0FFEE;
  std::uint32_t weeks = 52;
  AgentCounts agents;
  std::int64_t weekly_grant = 1500;
  std::int64_t payout_per_2min = 5;
  std::uint32_t tax_percent = 15;
  std::int64_t supply_cap = kSupplyCap;
  std::uint32_t anti_farm_strength = 50;
  std::vector<ShockEvent> events;
  bool operator==(const Scenario&) const = default;
};

enum class ScenarioError : std::uint8_t {
  none,
  malformed_line,
  unknown_field,
  invalid_number,
  invalid_event,
  out_of_range,
};

struct ScenarioParseResult {
  Scenario scenario;
  ScenarioError error = ScenarioError::none;
  std::size_t line = 0;
  std::string field;
  [[nodiscard]] bool ok() const { return error == ScenarioError::none; }
};

namespace detail {

inline std::string_view trim(std::string_view value) {
  while (!value.empty() && (value.front() == ' ' || value.front() == '\t' || value.front() == '\r')) value.remove_prefix(1);
  while (!value.empty() && (value.back() == ' ' || value.back() == '\t' || value.back() == '\r')) value.remove_suffix(1);
  return value;
}

template <typename Integer>
bool parse_integer(std::string_view text, Integer& value) {
  text = trim(text);
  int base = 10;
  if (text.size() > 2 && text[0] == '0' && (text[1] == 'x' || text[1] == 'X')) {
    text.remove_prefix(2);
    base = 16;
  }
  if (text.empty()) return false;
  const char* const begin = text.data();
  const char* const end = begin + text.size();
  const auto [ptr, error] = std::from_chars(begin, end, value, base);
  return error == std::errc{} && ptr == end;
}

// SIM-06: `week:type:magnitudePercent[:durationWeeks]`.
inline bool parse_event(std::string_view value, ShockEvent& event) {
  const auto field = [&value]() -> std::string_view {
    const std::size_t colon = value.find(':');
    const std::string_view head = trim(value.substr(0, colon));
    value = colon == std::string_view::npos ? std::string_view{}
                                            : value.substr(colon + 1);
    return head;
  };
  const std::string_view week_text = field();
  const std::string_view type_text = field();
  const std::string_view magnitude_text = field();
  const std::string_view duration_text = field();
  if (week_text.empty() || type_text.empty() || magnitude_text.empty()) return false;
  if (!trim(value).empty()) return false;  // trailing junk
  if (!parse_integer(week_text, event.week)) return false;
  event.type = shock_from_name(type_text);
  if (event.type == ShockType::none) return false;
  if (!parse_integer(magnitude_text, event.magnitude_percent)) return false;
  event.duration_weeks = 1;
  if (!duration_text.empty() && !parse_integer(duration_text, event.duration_weeks)) return false;
  return true;
}

inline std::uint64_t splitmix64(std::uint64_t& state) {
  std::uint64_t value = (state += 0x9E3779B97F4A7C15ULL);
  value = (value ^ (value >> 30U)) * 0xBF58476D1CE4E5B9ULL;
  value = (value ^ (value >> 27U)) * 0x94D049BB133111EBULL;
  return value ^ (value >> 31U);
}

}  // namespace detail

inline ScenarioParseResult parse_scenario(std::string_view text) {
  ScenarioParseResult result;
  std::size_t line_number = 0;
  while (!text.empty()) {
    ++line_number;
    const std::size_t newline = text.find('\n');
    std::string_view line = detail::trim(text.substr(0, newline));
    text = newline == std::string_view::npos ? std::string_view{} : text.substr(newline + 1);
    if (line.empty() || line.front() == '#') continue;
    const std::size_t equals = line.find('=');
    if (equals == std::string_view::npos) {
      result.error = ScenarioError::malformed_line;
      result.line = line_number;
      return result;
    }
    const std::string_view key = detail::trim(line.substr(0, equals));
    const std::string_view value = detail::trim(line.substr(equals + 1));
    if (key == "event") {
      ShockEvent event;
      if (!detail::parse_event(value, event)) {
        result.error = ScenarioError::invalid_event;
        result.line = line_number;
        result.field = "event";
        return result;
      }
      result.scenario.events.push_back(event);
      continue;
    }
    bool parsed = false;
#define POKO_SIM_FIELD(name, target) if (key == name) parsed = detail::parse_integer(value, target); else
    POKO_SIM_FIELD("version", result.scenario.version)
    POKO_SIM_FIELD("seed", result.scenario.seed)
    POKO_SIM_FIELD("weeks", result.scenario.weeks)
    POKO_SIM_FIELD("agents.casual", result.scenario.agents.casual)
    POKO_SIM_FIELD("agents.active", result.scenario.agents.active)
    POKO_SIM_FIELD("agents.developer", result.scenario.agents.developer)
    POKO_SIM_FIELD("agents.trader", result.scenario.agents.trader)
    POKO_SIM_FIELD("agents.farmer", result.scenario.agents.farmer)
    POKO_SIM_FIELD("agents.whale", result.scenario.agents.whale)
    POKO_SIM_FIELD("agents.sinker", result.scenario.agents.sinker)
    POKO_SIM_FIELD("rules.weeklyGrant", result.scenario.weekly_grant)
    POKO_SIM_FIELD("rules.payoutPer2Min", result.scenario.payout_per_2min)
    POKO_SIM_FIELD("rules.tax", result.scenario.tax_percent)
    POKO_SIM_FIELD("rules.supplyCap", result.scenario.supply_cap)
    POKO_SIM_FIELD("rules.antiFarmStrength", result.scenario.anti_farm_strength)
    {
      result.error = ScenarioError::unknown_field;
      result.line = line_number;
      result.field = std::string(key);
      return result;
    }
#undef POKO_SIM_FIELD
    if (!parsed) {
      result.error = ScenarioError::invalid_number;
      result.line = line_number;
      result.field = std::string(key);
      return result;
    }
  }
  if (result.scenario.version != 1 || result.scenario.weeks == 0 ||
      result.scenario.weeks > 520 || result.scenario.agents.total() == 0 ||
      result.scenario.agents.total() > 1'000'000 || result.scenario.weekly_grant < 0 ||
      result.scenario.payout_per_2min < 0 || result.scenario.tax_percent > 100 ||
      result.scenario.supply_cap <= 0 || result.scenario.anti_farm_strength > 100) {
    result.error = ScenarioError::out_of_range;
    return result;
  }
  if (result.scenario.events.size() > kMaxShockEvents) {
    result.error = ScenarioError::out_of_range;
    result.field = "event";
    return result;
  }
  for (const ShockEvent& event : result.scenario.events) {
    if (event.week == 0 || event.week > result.scenario.weeks ||
        event.magnitude_percent > kMaxShockMagnitude ||
        event.duration_weeks == 0 || event.duration_weeks > kMaxShockDuration) {
      result.error = ScenarioError::out_of_range;
      result.field = "event";
      return result;
    }
  }
  return result;
}

// SIM-08: canonical serializer. Emits the same key=value and event= lines
// parse_scenario accepts, in a fixed order, so a scenario round-trips back to an
// identical value. Dependency-free integer formatting keeps it locale-safe.
namespace detail {

inline void append_int(std::string& out, std::int64_t value) {
  char buffer[24];
  const auto [ptr, error] = std::to_chars(buffer, buffer + sizeof(buffer), value);
  (void)error;
  out.append(buffer, ptr);
}

inline void append_uint(std::string& out, std::uint64_t value) {
  char buffer[24];
  const auto [ptr, error] = std::to_chars(buffer, buffer + sizeof(buffer), value);
  (void)error;
  out.append(buffer, ptr);
}

inline void append_field(std::string& out, std::string_view key,
                         std::int64_t value) {
  out.append(key);
  out.push_back('=');
  append_int(out, value);
  out.push_back('\n');
}

}  // namespace detail

[[nodiscard]] inline std::string scenario_to_text(const Scenario& scenario) {
  std::string out;
  detail::append_field(out, "version", scenario.version);
  out.append("seed=");
  detail::append_uint(out, scenario.seed);
  out.push_back('\n');
  detail::append_field(out, "weeks", scenario.weeks);
  detail::append_field(out, "agents.casual", scenario.agents.casual);
  detail::append_field(out, "agents.active", scenario.agents.active);
  detail::append_field(out, "agents.developer", scenario.agents.developer);
  detail::append_field(out, "agents.trader", scenario.agents.trader);
  detail::append_field(out, "agents.farmer", scenario.agents.farmer);
  detail::append_field(out, "agents.whale", scenario.agents.whale);
  detail::append_field(out, "agents.sinker", scenario.agents.sinker);
  detail::append_field(out, "rules.weeklyGrant", scenario.weekly_grant);
  detail::append_field(out, "rules.payoutPer2Min", scenario.payout_per_2min);
  detail::append_field(out, "rules.tax", scenario.tax_percent);
  detail::append_field(out, "rules.supplyCap", scenario.supply_cap);
  detail::append_field(out, "rules.antiFarmStrength", scenario.anti_farm_strength);
  for (const ShockEvent& event : scenario.events) {
    out.append("event=");
    detail::append_uint(out, event.week);
    out.push_back(':');
    out.append(name(event.type));
    out.push_back(':');
    detail::append_uint(out, event.magnitude_percent);
    out.push_back(':');
    detail::append_uint(out, event.duration_weeks);
    out.push_back('\n');
  }
  return out;
}

class SeededRng {
 public:
  explicit SeededRng(std::uint64_t seed) {
    std::uint64_t state = seed;
    s0_ = detail::splitmix64(state);
    s1_ = detail::splitmix64(state);
    if ((s0_ | s1_) == 0) s1_ = 1;
  }

  [[nodiscard]] std::uint64_t next_u64() {
    std::uint64_t x = s0_;
    const std::uint64_t y = s1_;
    s0_ = y;
    x ^= x << 23U;
    s1_ = x ^ y ^ (x >> 17U) ^ (y >> 26U);
    return s1_ + y;
  }

  [[nodiscard]] std::uint32_t bounded(std::uint32_t upper_exclusive) {
    if (upper_exclusive == 0) return 0;
    const std::uint64_t limit = std::numeric_limits<std::uint64_t>::max() -
                                (std::numeric_limits<std::uint64_t>::max() % upper_exclusive);
    std::uint64_t value = 0;
    do { value = next_u64(); } while (value >= limit);
    return static_cast<std::uint32_t>(value % upper_exclusive);
  }

  [[nodiscard]] std::array<std::uint64_t, 2> state() const { return {s0_, s1_}; }

  static SeededRng from_state(std::uint64_t s0, std::uint64_t s1) {
    SeededRng rng(0);
    rng.s0_ = s0;
    rng.s1_ = s1;
    if ((rng.s0_ | rng.s1_) == 0) rng.s1_ = 1;
    return rng;
  }

 private:
  std::uint64_t s0_ = 0;
  std::uint64_t s1_ = 1;
};

}  // namespace poko::economy::sim
