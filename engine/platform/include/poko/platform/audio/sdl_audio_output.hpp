#pragma once
#include <cstdint>
#include <span>
#include <string>

namespace poko::platform {
// A1 (docs/plan/18 §2): SDL3 audio device backend. Opens an
// SDL_OpenAudioDeviceStream at 48 kHz stereo float32 and pulls interleaved
// stereo frames from the caller's callback on SDL's audio thread.
inline constexpr int kAudioSampleRate = 48000;
inline constexpr int kAudioChannels = 2;

enum class AudioError : std::uint8_t { none, platform_failure };

class SdlAudioOutput final {
 public:
  // Fills `out_stereo` (2 * frames floats, interleaved L/R) with the next mix.
  using PullFn = void (*)(void* user, std::span<float> out_stereo);

  SdlAudioOutput() noexcept = default;
  ~SdlAudioOutput();
  SdlAudioOutput(const SdlAudioOutput&) = delete;
  SdlAudioOutput& operator=(const SdlAudioOutput&) = delete;

  // Opens (and starts) the default playback device. `user` is passed back to
  // `pull`. Returns platform_failure with `error` set on failure.
  [[nodiscard]] AudioError open(void* user, PullFn pull, std::string* error = nullptr) noexcept;
  void close() noexcept;
  void set_paused(bool paused) noexcept;
  [[nodiscard]] bool is_open() const noexcept { return stream_ != nullptr; }

  // Called from the SDL audio callback (exposed for the cpp trampoline).
  void pump(void* stream, int additional_bytes) noexcept;

 private:
  static constexpr int kMaxFramesPerCall = 2048;
  void* stream_ = nullptr;
  void* user_ = nullptr;
  PullFn pull_ = nullptr;
  bool subsystem_ = false;
  float scratch_[kMaxFramesPerCall * kAudioChannels] = {};
};
}  // namespace poko::platform
