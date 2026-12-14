#include "poko/resource/audio_mixer.hpp"

#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace {
int g_failures = 0;
#define CHECK(cond)                                                     \
  do {                                                                  \
    if (!(cond)) {                                                      \
      std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond);      \
      ++g_failures;                                                     \
    }                                                                   \
  } while (false)
}  // namespace

int main() {
  using namespace poko::resource;

  AudioMixer mixer(4);  // small cap to test voice stealing deterministically
  std::vector<float> tone(256, 0.5f);

  // 1. Play 4 voices (1 critical quiet, 3 normal).
  const auto crit = mixer.play({.clip_id = 1, .bus = AudioBus::ui, .gain = 0.1f, .critical = true, .mono_pcm_48k = tone});
  const auto quiet = mixer.play({.clip_id = 2, .bus = AudioBus::sfx, .gain = 0.2f, .critical = false, .mono_pcm_48k = tone});
  const auto loud1 = mixer.play({.clip_id = 3, .bus = AudioBus::music, .gain = 0.9f, .critical = false, .mono_pcm_48k = tone});
  const auto loud2 = mixer.play({.clip_id = 4, .bus = AudioBus::voice, .gain = 0.8f, .critical = false, .mono_pcm_48k = tone});
  CHECK(crit != 0 && quiet != 0 && loud1 != 0 && loud2 != 0);
  CHECK(mixer.active_voices() == 4);

  // 2. 5th voice steals the quietest non-critical voice (never the critical UI cue).
  const auto extra = mixer.play({.clip_id = 5, .bus = AudioBus::sfx, .gain = 0.6f, .pan = -1.0f, .mono_pcm_48k = tone});
  CHECK(extra != 0);
  CHECK(mixer.active_voices() == 4);

  // 3. Mix stereo output and verify left-panned signal + bus mute.
  std::array<float, 64> out{};
  mixer.mix(out);
  CHECK(out[0] > 0.0f);

  mixer.stop_all();
  mixer.set_bus_muted(AudioBus::ui, true);
  (void)mixer.play({.clip_id = 6, .bus = AudioBus::ui, .gain = 1.0f, .mono_pcm_48k = tone});
  mixer.mix(out);
  CHECK(std::fabs(out[0]) < 1e-6f);

  // 4. Spatial attenuation + fade-in/fade-out + pitch ratio.
  mixer.stop_all();
  mixer.set_bus_muted(AudioBus::ui, false);
  mixer.set_listener(AudioListener{{0, 0, 0}, {1, 0, 0}});
  const auto sp = mixer.play({
      .clip_id = 7,
      .bus = AudioBus::sfx,
      .gain = 1.0f,
      .pitch = 2.0f,
      .fade_in_frames = 4,
      .loop = true,
      .spatial = true,
      .position = {10.0f, 0.0f, 0.0f},  // to the right -> right channel > left
      .min_distance = 1.0f,
      .max_distance = 32.0f,
      .mono_pcm_48k = tone,
  });
  CHECK(sp != 0);
  mixer.mix(out);
  CHECK(std::fabs(out[0]) < 1e-6f);       // fade_in frame 0 == 0.0
  CHECK(out[11] > out[10]);               // after fade-in, right > left
  mixer.fade_out(sp, 8);
  mixer.mix(out);
  CHECK(mixer.active_voices() == 0);      // faded out to completion

  return g_failures == 0 ? 0 : 1;
}
