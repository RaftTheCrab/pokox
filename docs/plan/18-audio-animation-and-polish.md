# 18 — Audio, Character Animation & Game Feel Spec

**Goal:** Ensure `Poko` feels alive and responsive (audio feedback, walk/idle animation, hit/score cues) without breaking fixed-point determinism (`G2`).

## 1. Strict Separation: Simulation vs. Presentation

- **Deterministic simulation (`G2`):** Audio playback and animation bone blending are **presentation-only**—they never mutate `WorldHostContext`, `PkbAuthority`, or tick hashes.
- **Event-driven triggers:** Simulation emits lightweight deterministic events per tick (e.g., `PlayerMoved`, `GoalScored`, `HazardKnockback`, `ButtonClicked`), and the client's presentation layer maps them to audio/animation.

## 2. Audio Pipeline (`engine/audio/`)

- **Backend:** SDL3 audio stream (`SDL_OpenAudioDeviceStream`) on Windows/Android—zero extra third-party audio SDK required for V1.0.
- **Mixer channels:** `Master`, `SFX`, `Music`, `UI` (persisted in client settings `ui_input_settings` / local config).
- **Mute hostcall surface (optional/presentation-gated):**
  - `audio_play(sound_id: i32, volume_q16: i32)` — queued as a presentation hint, capped per tick (max `8` concurrent voices) so a runaway script cannot clip or OOM the audio mixer.
- **Asset format & safety:** Validate WAV/OGG headers, cap decoded PCM buffer size (`<= 16 MB` per clip), reject malformed chunks cleanly.

## 3. Character Animation (`engine/animation/`, `Poko.pmes`)

- **V1.0 minimal rig:** `Poko.pmes` supports procedural + keyframed `Idle`, `Walk`, and `Celebrate/Score` poses driven by entity velocity and `yaw` (zero impact on server physics capsule).
- **V2.0 full skeletal blend:** Hardware skinning / dual-quaternion or matrix palette in `vulkan_mesh_pass`, deterministic pose sampling at `t = tick * dt`.

## 4. Game Feel ("Juice")

- **Input responsiveness:** Camera orbit, WASD acceleration, and UI hover/press states respond within 1 frame (`<= 16.6 ms`).
- **Score & Hazard feedback:**
  - Reaching `goal_pad`: brief gold flash + chime + HUD score pop.
  - Hitting `pillar`: knockback impulse + screen-shake (configurable/disableable in Accessibility settings!) + thud SFX.
