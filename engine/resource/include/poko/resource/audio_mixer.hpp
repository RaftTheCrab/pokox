#pragma once

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace poko::resource {

// Spec 25 / Track 5: Pull-based audio mixer graph:
//   voice -> group bus (music, sfx, voice, ui) -> master -> stereo output
// Max 256 voices on Windows, 128 on Android; exceeding the cap steals the
// quietest non-critical voice.

inline constexpr std::size_t kMaxVoicesWindows = 256;
inline constexpr std::size_t kMaxVoicesAndroid = 128;

enum class AudioBus : std::uint8_t {
  music = 0,
  sfx = 1,
  voice = 2,
  ui = 3,
  count = 4,
};

struct AudioListener {
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  std::array<float, 3> right{1.0f, 0.0f, 0.0f};
};

struct AudioVoiceDesc {
  std::uint32_t clip_id = 0;
  AudioBus bus = AudioBus::sfx;
  float gain = 1.0f;       // 0.0 .. 2.0
  float pan = 0.0f;        // -1.0 (left) .. +1.0 (right), equal-power
  float pitch = 1.0f;      // 0.25 .. 4.0 playback speed ratio
  std::uint32_t fade_in_frames = 0;
  bool loop = false;
  bool critical = false;   // protected from voice stealing when possible
  bool spatial = false;
  std::array<float, 3> position{0.0f, 0.0f, 0.0f};
  float min_distance = 1.0f;
  float max_distance = 32.0f;
  std::span<const float> mono_pcm_48k;
};

class AudioMixer {
 public:
  explicit AudioMixer(std::size_t max_voices = kMaxVoicesWindows);

  void set_master_gain(float gain) noexcept;
  void set_bus_gain(AudioBus bus, float gain) noexcept;
  void set_bus_muted(AudioBus bus, bool muted) noexcept;
  void set_listener(const AudioListener& listener) noexcept;

  // Starts a voice and returns its handle (0 only on empty PCM).
  // If all voice slots are busy, steals the quietest non-critical voice.
  [[nodiscard]] std::uint32_t play(const AudioVoiceDesc& desc);
  void fade_out(std::uint32_t voice_handle, std::uint32_t frames);
  void stop(std::uint32_t voice_handle);
  void stop_all();

  // Pulls `frame_count` stereo frames (2 * frame_count floats, interleaved L/R)
  // into `out_stereo`, clamped to [-1.0, 1.0].
  void mix(std::span<float> out_stereo);

  [[nodiscard]] std::size_t active_voices() const noexcept;
  [[nodiscard]] std::size_t max_voices() const noexcept { return max_voices_; }

 private:
  struct VoiceSlot {
    bool active = false;
    std::uint32_t handle = 0;
    AudioBus bus = AudioBus::sfx;
    float gain = 1.0f;
    float pan = 0.0f;
    float pitch = 1.0f;
    bool loop = false;
    bool critical = false;
    bool spatial = false;
    std::array<float, 3> position{0.0f, 0.0f, 0.0f};
    float min_distance = 1.0f;
    float max_distance = 32.0f;
    std::uint32_t fade_in_total = 0;
    std::uint32_t fade_in_pos = 0;
    std::uint32_t fade_out_total = 0;
    std::uint32_t fade_out_rem = 0;
    std::span<const float> pcm;
    double cursor = 0.0;
  };

  std::size_t max_voices_ = kMaxVoicesWindows;
  std::uint32_t next_handle_ = 1;
  float master_gain_ = 1.0f;
  AudioListener listener_{};
  std::array<float, static_cast<std::size_t>(AudioBus::count)> bus_gain_{1.0f, 1.0f, 1.0f, 1.0f};
  std::array<bool, static_cast<std::size_t>(AudioBus::count)> bus_muted_{false, false, false, false};
  std::vector<VoiceSlot> voices_;
};

}  // namespace poko::resource
