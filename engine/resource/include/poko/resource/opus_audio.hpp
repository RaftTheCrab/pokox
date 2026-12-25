// AST-03: Opus audio pipeline (spec 15 "Audio handling").
//
// Studio encodes every WAV/FLAC/MP3 source once into Opus in Ogg. The
// runtime never parses the source formats. At load the engine either:
//   - STREAMS the clip page by page from its chunk (range reads), or
//   - DECODES it fully into 16-bit PCM and keeps it resident.
//
// Spec rule: "Tracks over 10 s stream from chunk; shorter decode fully."
// Import setting "Audio streaming: music/SFX, default by duration": the
// developer can force a clip to stream (music) or to decode (SFX); left at
// the default, duration decides.
//
// Two safety properties this module guarantees:
//   1. The 10 s boundary is compared in exact sample frames, never in
//      rounded milliseconds, so 10.000 s decodes and one frame more streams
//      on every machine and compiler.
//   2. Decoded audio has a hard budget (128 MB Windows, 64 MB Android). A
//      clip that would push the resident set over budget is DEMOTED to
//      streaming rather than refused, so a sound effect always plays. Only
//      a clip that cannot even be planned (bad rate, channel count, empty)
//      is refused.
//
// Opus works internally at 48 kHz. Decoded sizes are computed at 48 kHz
// regardless of the source rate, because that is what the decoder emits.
// The libopus encoder, Ogg muxer and runtime decoder live elsewhere; this
// header is the plan and the policy they are driven by.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <string>
#include <string_view>

namespace poko::resource {

inline constexpr std::uint32_t kOpusDecodeRate = 48000;
inline constexpr std::uint32_t kStreamThresholdSeconds = 10;
inline constexpr std::uint32_t kDefaultAudioBitrateKbps = 96;
inline constexpr std::uint64_t kDecodedBudgetWindows = std::uint64_t{128} << 20;  // 128 MB
inline constexpr std::uint64_t kDecodedBudgetAndroid = std::uint64_t{64} << 20;   // 64 MB
inline constexpr std::uint32_t kMaxAudioChannels = 2;
// Spec 15 limit: "50 MB source file".
inline constexpr std::uint64_t kMaxAudioSourceBytes = std::uint64_t{50} << 20;

enum class AudioError : std::uint8_t {
  none,
  empty_source,          // zero frames
  invalid_sample_rate,   // not a rate the importer accepts
  invalid_channels,      // 0, or more than stereo
  invalid_bitrate,       // not 64 / 96 / 128
  source_too_large,      // over the 50 MB source cap
  invalid_source_hash,
  unknown_clip,          // budget release of a clip that was never admitted
  duplicate_clip,        // budget admit of an id already resident
};

[[nodiscard]] inline const char* audio_error_name(AudioError error) {
  switch (error) {
    case AudioError::none: return "none";
    case AudioError::empty_source: return "empty_source";
    case AudioError::invalid_sample_rate: return "invalid_sample_rate";
    case AudioError::invalid_channels: return "invalid_channels";
    case AudioError::invalid_bitrate: return "invalid_bitrate";
    case AudioError::source_too_large: return "source_too_large";
    case AudioError::invalid_source_hash: return "invalid_source_hash";
    case AudioError::unknown_clip: return "unknown_clip";
    case AudioError::duplicate_clip: return "duplicate_clip";
  }
  return "unknown";
}

// The `.meta` streaming switch. `by_duration` is the spec default.
enum class AudioCategory : std::uint8_t { by_duration, music, sfx };

enum class PlaybackMode : std::uint8_t { decoded, streamed };

[[nodiscard]] inline const char* playback_mode_name(PlaybackMode mode) {
  return mode == PlaybackMode::streamed ? "streamed" : "decoded";
}

enum class AudioPlatform : std::uint8_t { windows, android };

[[nodiscard]] inline std::uint64_t decoded_budget_for(AudioPlatform platform) {
  return platform == AudioPlatform::android ? kDecodedBudgetAndroid : kDecodedBudgetWindows;
}

struct AudioSource {
  std::uint32_t sample_rate = 0;
  std::uint32_t channels = 0;
  std::uint64_t frames = 0;        // samples per channel
  std::uint64_t source_bytes = 0;  // size of the WAV/FLAC/MP3 on disk
};

struct AudioImportSettings {
  std::uint32_t bitrate_kbps = kDefaultAudioBitrateKbps;
  AudioCategory category = AudioCategory::by_duration;

  [[nodiscard]] bool operator==(const AudioImportSettings&) const = default;
};

struct AudioPlan {
  PlaybackMode mode = PlaybackMode::decoded;
  std::uint64_t duration_ms = 0;        // floor; for display only, never for policy
  std::uint64_t decoded_bytes = 0;      // 16-bit PCM at 48 kHz, what decoding would cost
  std::uint64_t encoded_bytes_estimate = 0;
  std::uint32_t channels = 0;
  std::uint32_t bitrate_kbps = 0;
  std::string import_key;
  AudioError error = AudioError::none;

  [[nodiscard]] bool ok() const { return error == AudioError::none; }
};

namespace opus_detail {

// Opus encoder input rates. Sources at other rates are rejected rather than
// silently resampled with an unpinned filter.
[[nodiscard]] inline bool is_supported_rate(std::uint32_t rate) {
  switch (rate) {
    case 8000: case 12000: case 16000: case 22050: case 24000:
    case 32000: case 44100: case 48000:
      return true;
    default:
      return false;
  }
}

[[nodiscard]] inline bool is_supported_bitrate(std::uint32_t kbps) {
  return kbps == 64 || kbps == 96 || kbps == 128;
}

inline void append_uint(std::string& out, std::uint64_t value) {
  char buffer[21];
  std::size_t length = 0;
  if (value == 0) buffer[length++] = '0';
  while (value > 0 && length < sizeof(buffer)) {
    buffer[length++] = static_cast<char>('0' + (value % 10));
    value /= 10;
  }
  while (length > 0) out.push_back(buffer[--length]);
}

[[nodiscard]] inline const char* category_token(AudioCategory category) {
  switch (category) {
    case AudioCategory::music: return "music";
    case AudioCategory::sfx: return "sfx";
    case AudioCategory::by_duration: return "auto";
  }
  return "auto";
}

}  // namespace opus_detail

// The duration rule in exact integer frames: a clip is "over 10 s" when
// frames / rate > 10, i.e. frames > 10 * rate. No division, no rounding.
[[nodiscard]] inline bool longer_than_stream_threshold(std::uint64_t frames,
                                                       std::uint32_t sample_rate) {
  return frames > std::uint64_t{kStreamThresholdSeconds} * sample_rate;
}

// Frames the 48 kHz decoder emits for a source of `frames` at `rate`,
// rounded up so the budget never under-counts.
[[nodiscard]] inline std::uint64_t frames_at_decode_rate(std::uint64_t frames,
                                                         std::uint32_t rate) {
  const std::uint64_t scaled = frames * kOpusDecodeRate;
  return scaled / rate + (scaled % rate != 0 ? 1 : 0);
}

[[nodiscard]] inline AudioPlan plan_audio(const AudioSource& source,
                                          const AudioImportSettings& settings,
                                          std::string_view source_hash) {
  AudioPlan plan;
  if (source.frames == 0) {
    plan.error = AudioError::empty_source;
    return plan;
  }
  if (!opus_detail::is_supported_rate(source.sample_rate)) {
    plan.error = AudioError::invalid_sample_rate;
    return plan;
  }
  if (source.channels == 0 || source.channels > kMaxAudioChannels) {
    plan.error = AudioError::invalid_channels;
    return plan;
  }
  if (!opus_detail::is_supported_bitrate(settings.bitrate_kbps)) {
    plan.error = AudioError::invalid_bitrate;
    return plan;
  }
  if (source.source_bytes > kMaxAudioSourceBytes) {
    plan.error = AudioError::source_too_large;
    return plan;
  }
  if (source_hash.empty()) {
    plan.error = AudioError::invalid_source_hash;
    return plan;
  }

  plan.channels = source.channels;
  plan.bitrate_kbps = settings.bitrate_kbps;
  plan.duration_ms = source.frames * 1000 / source.sample_rate;
  plan.decoded_bytes =
      frames_at_decode_rate(source.frames, source.sample_rate) * source.channels * 2;
  // bits/s * seconds / 8, computed in frames to stay exact until the final
  // division; container overhead is not included (an estimate, not a cap).
  plan.encoded_bytes_estimate = static_cast<std::uint64_t>(settings.bitrate_kbps) * 1000 *
                                source.frames / source.sample_rate / 8;

  switch (settings.category) {
    case AudioCategory::music:
      plan.mode = PlaybackMode::streamed;
      break;
    case AudioCategory::sfx:
      plan.mode = PlaybackMode::decoded;
      break;
    case AudioCategory::by_duration:
      plan.mode = longer_than_stream_threshold(source.frames, source.sample_rate)
                      ? PlaybackMode::streamed
                      : PlaybackMode::decoded;
      break;
  }

  // The key covers what changes the encoded bytes: source digest, bitrate,
  // rate and channel layout. The category is a playback decision, so
  // switching a clip between music and SFX keeps its CID.
  std::string key = "ast03:";
  key.append(source_hash);
  key.append(":kbps=");
  opus_detail::append_uint(key, settings.bitrate_kbps);
  key.append(":rate=");
  opus_detail::append_uint(key, source.sample_rate);
  key.append(":ch=");
  opus_detail::append_uint(key, source.channels);
  key.append(":frames=");
  opus_detail::append_uint(key, source.frames);
  plan.import_key = std::move(key);
  return plan;
}

// Outcome of asking the runtime to make a clip playable.
struct AdmitResult {
  PlaybackMode mode = PlaybackMode::decoded;
  bool demoted = false;  // wanted decoded, budget forced streaming
  AudioError error = AudioError::none;

  [[nodiscard]] bool ok() const { return error == AudioError::none; }
};

// The resident decoded-audio budget for one platform. Streamed clips cost no
// decoded memory and never touch it. Ordered map so iteration (and any
// debug dump) is deterministic.
class DecodedAudioBudget {
 public:
  explicit DecodedAudioBudget(AudioPlatform platform)
      : cap_(decoded_budget_for(platform)) {}
  explicit DecodedAudioBudget(std::uint64_t cap_bytes) : cap_(cap_bytes) {}

  // Makes `plan` playable under id `clip_id`. A decoded plan that fits is
  // kept resident; one that does not fit is demoted to streaming so the
  // sound still plays. A streamed plan is admitted without cost.
  AdmitResult admit(std::string_view clip_id, const AudioPlan& plan) {
    AdmitResult out;
    if (!plan.ok()) {
      out.error = plan.error;
      return out;
    }
    const std::string key(clip_id);
    if (resident_.count(key) != 0) {
      out.error = AudioError::duplicate_clip;
      return out;
    }
    if (plan.mode == PlaybackMode::streamed) {
      out.mode = PlaybackMode::streamed;
      ++streamed_;
      return out;
    }
    if (used_ + plan.decoded_bytes > cap_) {
      out.mode = PlaybackMode::streamed;
      out.demoted = true;
      ++demotions_;
      ++streamed_;
      return out;
    }
    resident_.emplace(key, plan.decoded_bytes);
    used_ += plan.decoded_bytes;
    out.mode = PlaybackMode::decoded;
    return out;
  }

  AudioError release(std::string_view clip_id) {
    auto it = resident_.find(std::string(clip_id));
    if (it == resident_.end()) return AudioError::unknown_clip;
    used_ -= it->second;
    resident_.erase(it);
    return AudioError::none;
  }

  [[nodiscard]] std::uint64_t used_bytes() const { return used_; }
  [[nodiscard]] std::uint64_t cap_bytes() const { return cap_; }
  [[nodiscard]] std::size_t resident_count() const { return resident_.size(); }
  [[nodiscard]] std::uint64_t demotions() const { return demotions_; }
  [[nodiscard]] std::uint64_t streamed_admits() const { return streamed_; }

 private:
  std::uint64_t cap_;
  std::uint64_t used_ = 0;
  std::uint64_t demotions_ = 0;
  std::uint64_t streamed_ = 0;
  std::map<std::string, std::uint64_t> resident_;
};

}  // namespace poko::resource
