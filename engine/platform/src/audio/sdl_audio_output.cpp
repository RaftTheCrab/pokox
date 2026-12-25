#include "poko/platform/audio/sdl_audio_output.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

namespace poko::platform {
namespace {
void SDLCALL audio_trampoline(void* userdata, SDL_AudioStream* stream, int additional_bytes,
                              int /*total_bytes*/) {
  if (userdata != nullptr) static_cast<SdlAudioOutput*>(userdata)->pump(stream, additional_bytes);
}

void set_error(std::string* error, const char* message) {
  if (error != nullptr) *error = message;
}
}  // namespace

SdlAudioOutput::~SdlAudioOutput() { close(); }

AudioError SdlAudioOutput::open(void* user, PullFn pull, std::string* error) noexcept {
  if (stream_ != nullptr) {
    set_error(error, "audio output already open");
    return AudioError::platform_failure;
  }
  if (pull == nullptr) {
    set_error(error, "audio output requires a pull callback");
    return AudioError::platform_failure;
  }
  try {
    if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) {
      if (error != nullptr) *error = std::string("SDL_InitSubSystem(audio): ") + SDL_GetError();
      return AudioError::platform_failure;
    }
    subsystem_ = true;
    SDL_AudioSpec spec{};
    spec.format = SDL_AUDIO_F32;
    spec.channels = kAudioChannels;
    spec.freq = kAudioSampleRate;
    user_ = user;
    pull_ = pull;
    SDL_AudioStream* stream =
        SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, audio_trampoline, this);
    if (stream == nullptr) {
      if (error != nullptr) *error = std::string("SDL_OpenAudioDeviceStream: ") + SDL_GetError();
      pull_ = nullptr;
      user_ = nullptr;
      SDL_QuitSubSystem(SDL_INIT_AUDIO);
      subsystem_ = false;
      return AudioError::platform_failure;
    }
    stream_ = stream;
    if (!SDL_ResumeAudioStreamDevice(stream)) {
      if (error != nullptr) *error = std::string("SDL_ResumeAudioStreamDevice: ") + SDL_GetError();
      close();
      return AudioError::platform_failure;
    }
    return AudioError::none;
  } catch (...) {
    close();
    set_error(error, "audio output initialization failed");
    return AudioError::platform_failure;
  }
}

void SdlAudioOutput::close() noexcept {
  if (stream_ != nullptr) {
    SDL_DestroyAudioStream(static_cast<SDL_AudioStream*>(stream_));
    stream_ = nullptr;
  }
  pull_ = nullptr;
  user_ = nullptr;
  if (subsystem_) {
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
    subsystem_ = false;
  }
}

void SdlAudioOutput::set_paused(bool paused) noexcept {
  if (stream_ == nullptr) return;
  auto* stream = static_cast<SDL_AudioStream*>(stream_);
  if (paused)
    SDL_PauseAudioStreamDevice(stream);
  else
    SDL_ResumeAudioStreamDevice(stream);
}

void SdlAudioOutput::pump(void* stream, int additional_bytes) noexcept {
  if (stream == nullptr || pull_ == nullptr || additional_bytes <= 0) return;
  auto* audio_stream = static_cast<SDL_AudioStream*>(stream);
  const int bytes_per_frame = static_cast<int>(sizeof(float)) * kAudioChannels;
  int remaining = additional_bytes;
  while (remaining > 0) {
    const int frames = std::min(remaining / bytes_per_frame, kMaxFramesPerCall);
    if (frames <= 0) break;
    const std::span<float> out(scratch_, static_cast<std::size_t>(frames) * kAudioChannels);
    std::fill(out.begin(), out.end(), 0.0f);
    pull_(user_, out);
    const int bytes = frames * bytes_per_frame;
    SDL_PutAudioStreamData(audio_stream, scratch_, bytes);
    remaining -= bytes;
  }
}
}  // namespace poko::platform
