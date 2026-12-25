// AST-03 acceptance: "Stream vs decoded". Clips over 10 s stream, shorter
// ones decode, the boundary is exact, and the decoded budget demotes rather
// than refuses.
#include "poko/resource/opus_audio.hpp"

#include <cstdio>
#include <string>

namespace {
int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
  std::fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); ++failures; \
} } while (0)

using namespace poko::resource;

constexpr char kHash[] = "a1b2c3d4e5f60718";

AudioSource clip(std::uint32_t rate, std::uint32_t channels, std::uint64_t frames) {
  return AudioSource{rate, channels, frames, 1024};
}
}  // namespace

int main() {
  const AudioImportSettings defaults;  // 96 kbps, by duration

  // --- ACCEPTANCE: stream versus decoded by duration --------------------
  {
    // 2 s footstep at 48 kHz mono: decoded.
    const AudioPlan sfx = plan_audio(clip(48000, 1, 96000), defaults, kHash);
    CHECK(sfx.ok() && sfx.mode == PlaybackMode::decoded);
    CHECK(sfx.duration_ms == 2000);

    // 3 min music bed at 44.1 kHz stereo: streamed.
    const AudioPlan music = plan_audio(clip(44100, 2, 44100ull * 180), defaults, kHash);
    CHECK(music.ok() && music.mode == PlaybackMode::streamed);
  }

  // --- The 10 s boundary is exact, in frames ----------------------------
  {
    // Exactly 10.000 s is NOT over 10 s, so it decodes.
    const AudioPlan at = plan_audio(clip(48000, 1, 480000), defaults, kHash);
    CHECK(at.ok() && at.mode == PlaybackMode::decoded);
    // One frame past streams.
    const AudioPlan past = plan_audio(clip(48000, 1, 480001), defaults, kHash);
    CHECK(past.ok() && past.mode == PlaybackMode::streamed);
    // Millisecond rounding would call both of these 10000 ms; the policy
    // must still tell them apart.
    CHECK(at.duration_ms == 10000 && past.duration_ms == 10000);

    // Same boundary at 44.1 kHz.
    CHECK(plan_audio(clip(44100, 2, 441000), defaults, kHash).mode == PlaybackMode::decoded);
    CHECK(plan_audio(clip(44100, 2, 441001), defaults, kHash).mode == PlaybackMode::streamed);

    CHECK(!longer_than_stream_threshold(480000, 48000));
    CHECK(longer_than_stream_threshold(480001, 48000));
  }

  // --- The .meta streaming switch overrides duration --------------------
  {
    AudioImportSettings music = defaults;
    music.category = AudioCategory::music;
    // A 3 s jingle flagged as music still streams.
    CHECK(plan_audio(clip(48000, 2, 144000), music, kHash).mode == PlaybackMode::streamed);

    AudioImportSettings sfx = defaults;
    sfx.category = AudioCategory::sfx;
    // A 20 s ambience flagged as SFX still decodes.
    CHECK(plan_audio(clip(48000, 1, 960000), sfx, kHash).mode == PlaybackMode::decoded);
  }

  // --- Decoded size is 16-bit PCM at 48 kHz -----------------------------
  {
    // 1 s stereo at 48 kHz: 48000 * 2 ch * 2 bytes.
    const AudioPlan a = plan_audio(clip(48000, 2, 48000), defaults, kHash);
    CHECK(a.decoded_bytes == 192000);
    // 1 s mono at 24 kHz still decodes to 48 kHz: 48000 * 1 * 2.
    const AudioPlan b = plan_audio(clip(24000, 1, 24000), defaults, kHash);
    CHECK(b.decoded_bytes == 96000);
    // 44.1 kHz rounds up, never down: 1 frame -> ceil(48000/44100) = 2 frames.
    CHECK(frames_at_decode_rate(1, 44100) == 2);
    CHECK(frames_at_decode_rate(44100, 44100) == 48000);

    // 10 s at 96 kbps is ~120,000 bytes before container overhead.
    const AudioPlan c = plan_audio(clip(48000, 2, 480000), defaults, kHash);
    CHECK(c.encoded_bytes_estimate == 120000);
  }

  // --- Determinism of the import key ------------------------------------
  {
    const AudioPlan a = plan_audio(clip(48000, 1, 96000), defaults, kHash);
    const AudioPlan b = plan_audio(clip(48000, 1, 96000), defaults, kHash);
    CHECK(!a.import_key.empty() && a.import_key == b.import_key);

    AudioImportSettings low = defaults;
    low.bitrate_kbps = 64;
    CHECK(plan_audio(clip(48000, 1, 96000), low, kHash).import_key != a.import_key);
    CHECK(plan_audio(clip(48000, 1, 96000), defaults, "ffff").import_key != a.import_key);

    // Category is a playback choice, not bytes: it keeps the CID.
    AudioImportSettings music = defaults;
    music.category = AudioCategory::music;
    CHECK(plan_audio(clip(48000, 1, 96000), music, kHash).import_key == a.import_key);
  }

  // --- Rejections --------------------------------------------------------
  {
    CHECK(plan_audio(clip(48000, 1, 0), defaults, kHash).error == AudioError::empty_source);
    CHECK(plan_audio(clip(11025, 1, 100), defaults, kHash).error ==
          AudioError::invalid_sample_rate);
    CHECK(plan_audio(clip(48000, 0, 100), defaults, kHash).error == AudioError::invalid_channels);
    CHECK(plan_audio(clip(48000, 6, 100), defaults, kHash).error == AudioError::invalid_channels);
    AudioImportSettings bad = defaults;
    bad.bitrate_kbps = 80;
    CHECK(plan_audio(clip(48000, 1, 100), bad, kHash).error == AudioError::invalid_bitrate);
    AudioSource huge = clip(48000, 1, 100);
    huge.source_bytes = kMaxAudioSourceBytes + 1;
    CHECK(plan_audio(huge, defaults, kHash).error == AudioError::source_too_large);
    CHECK(plan_audio(clip(48000, 1, 100), defaults, "").error ==
          AudioError::invalid_source_hash);
  }

  // --- Platform budgets --------------------------------------------------
  {
    CHECK(decoded_budget_for(AudioPlatform::windows) == (std::uint64_t{128} << 20));
    CHECK(decoded_budget_for(AudioPlatform::android) == (std::uint64_t{64} << 20));
    DecodedAudioBudget android(AudioPlatform::android);
    CHECK(android.cap_bytes() == kDecodedBudgetAndroid);
  }

  // --- Budget demotes, never refuses ------------------------------------
  {
    // A 400 KB budget and 192,000-byte decoded clips (1 s stereo 48 kHz).
    DecodedAudioBudget budget(400000);
    const AudioPlan one_second = plan_audio(clip(48000, 2, 48000), defaults, kHash);
    CHECK(one_second.decoded_bytes == 192000);

    const AdmitResult a = budget.admit("hit", one_second);
    const AdmitResult b = budget.admit("jump", one_second);
    CHECK(a.ok() && a.mode == PlaybackMode::decoded && !a.demoted);
    CHECK(b.ok() && b.mode == PlaybackMode::decoded && !b.demoted);
    CHECK(budget.used_bytes() == 384000 && budget.resident_count() == 2);

    // The third would reach 576,000 > 400,000: demoted to streaming, still
    // playable, and the resident set is untouched.
    const AdmitResult c = budget.admit("land", one_second);
    CHECK(c.ok() && c.mode == PlaybackMode::streamed && c.demoted);
    CHECK(budget.used_bytes() == 384000 && budget.resident_count() == 2);
    CHECK(budget.demotions() == 1);

    // Releasing frees room; the next admit decodes again.
    CHECK(budget.release("hit") == AudioError::none);
    CHECK(budget.used_bytes() == 192000);
    const AdmitResult d = budget.admit("land2", one_second);
    CHECK(d.ok() && d.mode == PlaybackMode::decoded && !d.demoted);

    // Streamed plans never cost decoded memory.
    const AudioPlan music = plan_audio(clip(48000, 2, 48000ull * 60), defaults, kHash);
    const AdmitResult e = budget.admit("bgm", music);
    CHECK(e.ok() && e.mode == PlaybackMode::streamed && !e.demoted);
    CHECK(budget.used_bytes() == 384000);

    // Bookkeeping errors.
    CHECK(budget.admit("jump", one_second).error == AudioError::duplicate_clip);
    CHECK(budget.release("never") == AudioError::unknown_clip);
    CHECK(budget.admit("bad", plan_audio(clip(48000, 1, 0), defaults, kHash)).error ==
          AudioError::empty_source);
  }

  if (failures) {
    std::fprintf(stderr, "%d check(s) failed\n", failures);
    return 1;
  }
  std::puts("AST-03 Opus pipeline: stream vs decoded passed");
  return 0;
}
