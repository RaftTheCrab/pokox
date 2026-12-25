#include "poko/resource/audio_mixer.hpp"

#include <algorithm>
#include <cmath>

namespace poko::resource {
namespace {

constexpr float kPiOver2 = 1.5707963267948966f;

void equal_power_pan(float pan, float& out_l, float& out_r) noexcept {
  const float p = std::clamp(pan, -1.0f, 1.0f);
  const float angle = (p + 1.0f) * 0.5f * kPiOver2;
  out_l = std::cos(angle);
  out_r = std::sin(angle);
}

void compute_spatial(const std::array<float, 3>& src,
                     const AudioListener& listener,
                     float min_dist,
                     float max_dist,
                     float& out_atten,
                     float& out_pan) noexcept {
  const float dx = src[0] - listener.position[0];
  const float dy = src[1] - listener.position[1];
  const float dz = src[2] - listener.position[2];
  const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

  const float min_d = std::max(0.01f, min_dist);
  const float max_d = std::max(min_d + 0.01f, max_dist);
  if (dist <= min_d) {
    out_atten = 1.0f;
  } else if (dist >= max_d) {
    out_atten = 0.0f;
  } else {
    const float t = (dist - min_d) / (max_d - min_d);
    out_atten = 1.0f - t;
  }

  if (dist > 1e-4f) {
    const float dot_r = (dx * listener.right[0] + dy * listener.right[1] + dz * listener.right[2]) / dist;
    out_pan = std::clamp(dot_r, -1.0f, 1.0f);
  } else {
    out_pan = 0.0f;
  }
}

}  // namespace

AudioMixer::AudioMixer(std::size_t max_voices)
    : max_voices_(std::max<std::size_t>(1, max_voices)), voices_(max_voices_) {}

void AudioMixer::set_master_gain(float gain) noexcept {
  master_gain_ = std::clamp(gain, 0.0f, 2.0f);
}

void AudioMixer::set_bus_gain(AudioBus bus, float gain) noexcept {
  const auto idx = static_cast<std::size_t>(bus);
  if (idx < bus_gain_.size()) bus_gain_[idx] = std::clamp(gain, 0.0f, 2.0f);
}

void AudioMixer::set_bus_muted(AudioBus bus, bool muted) noexcept {
  const auto idx = static_cast<std::size_t>(bus);
  if (idx < bus_muted_.size()) bus_muted_[idx] = muted;
}

void AudioMixer::set_listener(const AudioListener& listener) noexcept {
  listener_ = listener;
}

std::uint32_t AudioMixer::play(const AudioVoiceDesc& desc) {
  if (desc.mono_pcm_48k.empty()) return 0;

  std::size_t target = voices_.size();
  for (std::size_t i = 0; i < voices_.size(); ++i) {
    if (!voices_[i].active) {
      target = i;
      break;
    }
  }

  // Voice stealing: pick the quietest non-critical voice first.
  if (target == voices_.size()) {
    float quietest = 1e9f;
    for (std::size_t i = 0; i < voices_.size(); ++i) {
      if (voices_[i].critical) continue;
      if (voices_[i].gain < quietest) {
        quietest = voices_[i].gain;
        target = i;
      }
    }
    if (target == voices_.size()) {
      for (std::size_t i = 0; i < voices_.size(); ++i) {
        if (voices_[i].gain < quietest) {
          quietest = voices_[i].gain;
          target = i;
        }
      }
    }
  }

  auto& slot = voices_[target];
  slot.active = true;
  slot.handle = next_handle_++;
  if (next_handle_ == 0) next_handle_ = 1;
  slot.bus = desc.bus;
  slot.gain = std::clamp(desc.gain, 0.0f, 2.0f);
  slot.pan = std::clamp(desc.pan, -1.0f, 1.0f);
  slot.pitch = std::clamp(desc.pitch, 0.25f, 4.0f);
  slot.loop = desc.loop;
  slot.critical = desc.critical;
  slot.spatial = desc.spatial;
  slot.position = desc.position;
  slot.min_distance = desc.min_distance;
  slot.max_distance = desc.max_distance;
  slot.fade_in_total = desc.fade_in_frames;
  slot.fade_in_pos = 0;
  slot.fade_out_total = 0;
  slot.fade_out_rem = 0;
  slot.pcm = desc.mono_pcm_48k;
  slot.cursor = 0.0;
  return slot.handle;
}

void AudioMixer::fade_out(std::uint32_t voice_handle, std::uint32_t frames) {
  if (voice_handle == 0) return;
  for (auto& v : voices_) {
    if (v.active && v.handle == voice_handle) {
      if (frames == 0) {
        v.active = false;
        v.pcm = {};
      } else {
        v.fade_out_total = frames;
        v.fade_out_rem = frames;
      }
      return;
    }
  }
}

void AudioMixer::stop(std::uint32_t voice_handle) {
  fade_out(voice_handle, 0);
}

void AudioMixer::stop_all() {
  for (auto& v : voices_) {
    v.active = false;
    v.pcm = {};
  }
}

std::size_t AudioMixer::active_voices() const noexcept {
  std::size_t count = 0;
  for (const auto& v : voices_) {
    if (v.active) ++count;
  }
  return count;
}

void AudioMixer::mix(std::span<float> out_stereo) {
  std::fill(out_stereo.begin(), out_stereo.end(), 0.0f);
  const std::size_t frames = out_stereo.size() / 2;
  if (frames == 0) return;

  for (auto& v : voices_) {
    if (!v.active || v.pcm.empty()) continue;
    const auto bus_idx = static_cast<std::size_t>(v.bus);
    const float b_gain =
        (bus_idx < bus_gain_.size() && !bus_muted_[bus_idx]) ? bus_gain_[bus_idx] : 0.0f;

    float spatial_atten = 1.0f;
    float pan = v.pan;
    if (v.spatial) {
      compute_spatial(v.position, listener_, v.min_distance, v.max_distance, spatial_atten, pan);
    }

    const float base_gain = v.gain * b_gain * master_gain_ * spatial_atten;
    float pl = 0.0f;
    float pr = 0.0f;
    equal_power_pan(pan, pl, pr);

    const std::size_t pcm_len = v.pcm.size();
    for (std::size_t f = 0; f < frames; ++f) {
      if (v.cursor >= static_cast<double>(pcm_len)) {
        if (v.loop) {
          v.cursor = std::fmod(v.cursor, static_cast<double>(pcm_len));
        } else {
          v.active = false;
          break;
        }
      }

      // Linear interpolation for smooth pitch shifting.
      const std::size_t i0 = static_cast<std::size_t>(v.cursor);
      const std::size_t i1 = (i0 + 1 < pcm_len) ? (i0 + 1) : (v.loop ? 0 : i0);
      const float frac = static_cast<float>(v.cursor - static_cast<double>(i0));
      const float raw_sample = v.pcm[i0] + (v.pcm[i1] - v.pcm[i0]) * frac;

      float env = 1.0f;
      if (v.fade_in_total > 0 && v.fade_in_pos < v.fade_in_total) {
        env *= static_cast<float>(v.fade_in_pos) / static_cast<float>(v.fade_in_total);
        ++v.fade_in_pos;
      }
      if (v.fade_out_total > 0) {
        if (v.fade_out_rem == 0) {
          v.active = false;
          break;
        }
        env *= static_cast<float>(v.fade_out_rem) / static_cast<float>(v.fade_out_total);
        --v.fade_out_rem;
        if (v.fade_out_rem == 0) v.active = false;
      }

      const float s = raw_sample * base_gain * env;
      out_stereo[f * 2 + 0] += s * pl;
      out_stereo[f * 2 + 1] += s * pr;
      v.cursor += static_cast<double>(v.pitch);
      if (!v.active) break;
    }
  }

  for (float& sample : out_stereo) {
    sample = std::clamp(sample, -1.0f, 1.0f);
  }
}

}  // namespace poko::resource
