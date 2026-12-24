// ECO-07: publish weekly R with every formula input for independent audit.
#pragma once

#include "poko/economy/rate.hpp"

#include <iomanip>
#include <locale>
#include <optional>
#include <sstream>
#include <string>
#include <string_view>

namespace poko::economy {

struct RatePublication {
  std::string iso_week;
  RateInputs inputs;
  RateQuote quote;
  std::string json;
};

[[nodiscard]] inline bool valid_iso_week(std::string_view week) {
  if (week.size() != 8 || week[4] != '-' || week[5] != 'W') return false;
  constexpr std::size_t kDigitIndices[] = {0, 1, 2, 3, 6, 7};
  for (std::size_t i : kDigitIndices) {
    if (week[i] < '0' || week[i] > '9') return false;
  }
  const int number = (week[6] - '0') * 10 + (week[7] - '0');
  return number >= 1 && number <= 53;
}

[[nodiscard]] inline std::optional<RatePublication> publish_rate(
    const RateInputs& inputs, std::string_view iso_week) {
  if (!valid_iso_week(iso_week) || inputs.spent_7d < 0 || inputs.minted_7d < 0 ||
      inputs.to_void_7d < 0 || inputs.supply < 0 || inputs.cap <= 0 ||
      inputs.supply > inputs.cap || inputs.gini < 0.0 || inputs.gini > 1.0) {
    return std::nullopt;
  }
  RatePublication publication;
  publication.iso_week.assign(iso_week);
  publication.inputs = inputs;
  publication.quote = compute_rate(inputs);

  std::ostringstream out;
  out.imbue(std::locale::classic());
  out << std::fixed << std::setprecision(3)
      << R"({"iso_week":")" << publication.iso_week
      << R"(","inputs":{"spent_7d":)" << inputs.spent_7d
      << R"(,"minted_7d":)" << inputs.minted_7d
      << R"(,"to_void_7d":)" << inputs.to_void_7d
      << R"(,"gini":)" << inputs.gini
      << R"(,"supply":)" << inputs.supply
      << R"(,"cap":)" << inputs.cap
      << R"(},"outputs":{"velocity":)" << publication.quote.velocity
      << R"(,"sink_share":)" << publication.quote.sink_share
      << R"(,"raw":)" << publication.quote.raw
      << R"(,"rate":)" << publication.quote.rate
      << R"(,"near_cap":)" << (publication.quote.near_cap ? "true" : "false")
      << R"(,"sink_discount_percent":)" << publication.quote.sink_discount_percent
      << R"(,"grant_pokoins":)" << publication.quote.grant_pokoins()
      << "}}";
  publication.json = out.str();
  return publication;
}

}  // namespace poko::economy
