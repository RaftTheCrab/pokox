#include "poko/studio/ui_cues.hpp"

#include <limits>

namespace poko::studio {

std::string_view cue_event(Cue cue) {
  switch (cue) {
    case Cue::Focus: return "focus";
    case Cue::Success: return "success";
    case Cue::Error: return "error";
    case Cue::Warning: return "warning";
  }
  return {};
}

std::optional<Cue> cue_from_event(std::string_view event) {
  if (event == "focus") return Cue::Focus;
  if (event == "success") return Cue::Success;
  if (event == "error") return Cue::Error;
  if (event == "warning") return Cue::Warning;
  return std::nullopt;
}

bool CueRouter::enabled() const { return enabled_; }

void CueRouter::set_enabled(bool value) { enabled_ = value; }

std::uint32_t CueRouter::min_interval_ms(Cue cue) const {
  return cues_[index_of(cue)].interval_ms;
}

void CueRouter::set_min_interval_ms(Cue cue, std::uint32_t interval_ms) {
  cues_[index_of(cue)].interval_ms = interval_ms;
}

int CueRouter::gain(Cue cue) const { return static_cast<int>(cues_[index_of(cue)].gain); }

void CueRouter::set_gain(Cue cue, int value) {
  if (value < 0) value = 0;
  if (value > static_cast<int>(kMaxGain)) value = static_cast<int>(kMaxGain);
  cues_[index_of(cue)].gain = static_cast<std::uint8_t>(value);
}

bool CueRouter::muted(Cue cue) const { return cues_[index_of(cue)].muted; }

void CueRouter::set_muted(Cue cue, bool value) { cues_[index_of(cue)].muted = value; }

bool CueRouter::emit(Cue cue, std::uint64_t now_ms) {
  if (!enabled_) return false;
  Entry& entry = cues_[index_of(cue)];
  if (entry.muted) return false;
  if (entry.has_last) {
    const std::uint64_t elapsed =
        now_ms >= entry.last_ms
            ? now_ms - entry.last_ms
            : std::numeric_limits<std::uint64_t>::max();
    if (elapsed < entry.interval_ms) return false;
  }
  entry.last_ms = now_ms;
  entry.has_last = true;
  return true;
}

void CueRouter::reset_intervals() {
  for (Entry& entry : cues_) {
    entry.last_ms = 0;
    entry.has_last = false;
  }
}

}  // namespace poko::studio
